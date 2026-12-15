#include "platform.h"

#if D3M0N_QEMU_VIRTIO_GPU
#include "display/display.h"
#include "peripheral/usb.h"
#include "peripheral/virtio_mmio.h"
#include "log.h"
#include "../../compiler/sdk/lib/app/events.h"

#define VIRTIO_INPUT_DEVICE_ID	18u
#define VIRTIO_INPUT_MAX_EVENTS	32u

#define EV_SYN					0u
#define EV_KEY					1u
#define EV_REL					2u
#define SYN_REPORT				0u
#define REL_X					0u
#define REL_Y					1u
#define BTN_LEFT				0x110u
#define BTN_RIGHT				0x111u
#define BTN_MIDDLE				0x112u

#define MOD_LEFT_CTRL			(1u << 0)
#define MOD_LEFT_SHIFT			(1u << 1)
#define MOD_LEFT_ALT			(1u << 2)
#define MOD_LEFT_META			(1u << 3)
#define MOD_RIGHT_CTRL			(1u << 4)
#define MOD_RIGHT_SHIFT			(1u << 5)
#define MOD_RIGHT_ALT			(1u << 6)
#define MOD_RIGHT_META			(1u << 7)

typedef struct
{
	uint16_t type;
	uint16_t code;
	uint32_t value;
} __attribute__((packed)) t_virtio_input_event;

typedef struct
{
	t_virtio_device device;
	t_virtio_queue queue __attribute__((aligned(4096)));
	t_virtio_input_event events[VIRTIO_QUEUE_CAPACITY];
	uint8_t buffer_slot[VIRTIO_QUEUE_CAPACITY];
	int ready;
} t_virtio_input;

static t_virtio_input g_keyboard;
static t_virtio_input g_mouse;
static uint32_t g_keyboard_modifiers;
static int g_mouse_x = SCREEN_WIDTH / 2;
static int g_mouse_y = SCREEN_HEIGHT / 2;
static int g_mouse_dx;
static int g_mouse_dy;
static uint8_t g_mouse_buttons;
static uint8_t g_mouse_changed;
static uint32_t g_mouse_saved_pixels[CURSOR_SIZE * CURSOR_SIZE];
static int g_mouse_pixels_saved;

static int virtio_input_arm(t_virtio_input *input, uint8_t slot)
{
	t_virtio_segment segment;
	uint16_t descriptor_id;

	segment = (t_virtio_segment){(uint32_t)(uintptr_t)&input->events[slot],
		sizeof(input->events[slot]), 1};
	if (virtio_mmio_submit_async(&input->device, &segment, &descriptor_id))
		return -1;
	input->buffer_slot[descriptor_id] = slot;
	return 0;
}

static int virtio_input_init(t_virtio_input *input, uint32_t instance)
{
	if (virtio_mmio_init_instance(&input->device, VIRTIO_INPUT_DEVICE_ID,
		instance, &input->queue, VIRTIO_QUEUE_CAPACITY))
		return -1;
	input->ready = 1;
	for (uint32_t i = 0; i < VIRTIO_QUEUE_CAPACITY; ++i)
	{
		if (virtio_input_arm(input, (uint8_t)i))
		{
			input->ready = 0;
			return -1;
		}
	}
	return 0;
}

static int virtio_input_next(t_virtio_input *input, t_virtio_input_event *event)
{
	int result;
	uint16_t descriptor_id;
	uint8_t slot;

	if (!input->ready)
		return -1;
	result = virtio_mmio_poll(&input->device, &descriptor_id);
	if (result <= 0)
		return result;
	slot = input->buffer_slot[descriptor_id];
	*event = input->events[slot];
	if (virtio_input_arm(input, slot))
	{
		input->ready = 0;
		log("virtio input event queue could not be rearmed\n", LOG_ERROR);
		return -1;
	}
	return 1;
}

void usb_init(void)
{
	/* QEMU's MMIO slots are scanned in the reverse of device creation order. */
	if (virtio_input_init(&g_keyboard, 1))
		log("virtio keyboard initialization failed\n", LOG_ERROR);
	else
		log("virtio keyboard initialized\n", LOG_SUCCESS);
	if (virtio_input_init(&g_mouse, 0))
		log("virtio mouse initialization failed\n", LOG_ERROR);
	else
		log("virtio mouse initialized\n", LOG_SUCCESS);
}

int usb_enumerate(void)
{
	return g_keyboard.ready && g_mouse.ready ? 0 : -1;
}

void usb_mouse_hide(void)
{
	if (!g_mouse.ready || !g_mouse_pixels_saved)
		return;
	for (int y = 0; y < CURSOR_SIZE; ++y)
	{
		for (int x = 0; x < CURSOR_SIZE; ++x)
		{
			int px = g_mouse_x + x;
			int py = g_mouse_y + y;
			if (px >= 0 && px < SCREEN_WIDTH && py >= 0 && py < SCREEN_HEIGHT)
				put_pixel(px, py, g_mouse_saved_pixels[y * CURSOR_SIZE + x]);
		}
	}
	g_mouse_pixels_saved = 0;
}

void usb_mouse_redraw(void)
{
	if (!g_mouse.ready)
		return;
	usb_mouse_hide();
	for (int y = 0; y < CURSOR_SIZE; ++y)
	{
		for (int x = 0; x < CURSOR_SIZE; ++x)
		{
			int px = g_mouse_x + x;
			int py = g_mouse_y + y;
			if (px >= 0 && px < SCREEN_WIDTH && py >= 0 && py < SCREEN_HEIGHT)
			{
				g_mouse_saved_pixels[y * CURSOR_SIZE + x] = get_pixel(px, py);
				put_pixel(px, py, DISPLAY_COLORS[RED]);
			}
		}
	}
	g_mouse_pixels_saved = 1;
}

void reset_saved_mouse_pixels(void)
{
	g_mouse_pixels_saved = 0;
}

static void virtio_mouse_commit(void (*click_handler)(int, int, unsigned int))
{
	int moved = g_mouse_dx || g_mouse_dy;

	if (moved)
	{
		usb_mouse_hide();
		g_mouse_x += g_mouse_dx;
		g_mouse_y += g_mouse_dy;
		if (g_mouse_x < 0)
			g_mouse_x = 0;
		else if (g_mouse_x > SCREEN_WIDTH - CURSOR_SIZE)
			g_mouse_x = SCREEN_WIDTH - CURSOR_SIZE;
		if (g_mouse_y < 0)
			g_mouse_y = 0;
		else if (g_mouse_y > SCREEN_HEIGHT - CURSOR_SIZE)
			g_mouse_y = SCREEN_HEIGHT - CURSOR_SIZE;
		usb_mouse_redraw();
		if (display_present())
			log("virtio mouse cursor presentation failed\n", LOG_ERROR);
	}
	if ((g_mouse_changed || moved) && click_handler)
		click_handler(g_mouse_x, g_mouse_y - TOPBAR_HEIGHT, g_mouse_buttons);
	g_mouse_dx = 0;
	g_mouse_dy = 0;
	g_mouse_changed = 0;
}

int usb_mouse_poll(void (*click_handler)(int, int, unsigned int))
{
	t_virtio_input_event event;
	int processed = 0;

	for (uint32_t i = 0; i < VIRTIO_INPUT_MAX_EVENTS; ++i)
	{
		int result = virtio_input_next(&g_mouse, &event);
		if (result <= 0)
			return result < 0 ? result : processed;
		processed++;
		if (event.type == EV_REL)
		{
			if (event.code == REL_X)
				g_mouse_dx += (int32_t)event.value;
			else if (event.code == REL_Y)
				g_mouse_dy += (int32_t)event.value;
		}
		else if (event.type == EV_KEY &&
			(event.code == BTN_LEFT || event.code == BTN_RIGHT || event.code == BTN_MIDDLE))
		{
			uint8_t bit = event.code == BTN_LEFT ? 1u : event.code == BTN_RIGHT ? 2u : 4u;
			uint8_t old_buttons = g_mouse_buttons;
			if (event.value)
				g_mouse_buttons |= bit;
			else
				g_mouse_buttons &= (uint8_t)~bit;
			g_mouse_changed |= old_buttons != g_mouse_buttons;
		}
		else if (event.type == EV_SYN && event.code == SYN_REPORT)
			virtio_mouse_commit(click_handler);
	}
	return processed;
}

static void virtio_keyboard_modifier(uint16_t code, int pressed)
{
	uint32_t mask = 0;

	switch (code)
	{
	case 29: mask = MOD_LEFT_CTRL; break;
	case 42: mask = MOD_LEFT_SHIFT; break;
	case 56: mask = MOD_LEFT_ALT; break;
	case 97: mask = MOD_RIGHT_CTRL; break;
	case 54: mask = MOD_RIGHT_SHIFT; break;
	case 100: mask = MOD_RIGHT_ALT; break;
	case 125: mask = MOD_LEFT_META; break;
	case 126: mask = MOD_RIGHT_META; break;
	default: return;
	}
	if (pressed)
		g_keyboard_modifiers |= mask;
	else
		g_keyboard_modifiers &= ~mask;
}

static int virtio_key_to_ascii(uint16_t code, uint32_t modifiers)
{
	static const uint8_t linux_letter_codes[26] = {
		30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50,
		49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44
	};
	int shift = (modifiers & (MOD_LEFT_SHIFT | MOD_RIGHT_SHIFT)) != 0;

	for (uint32_t i = 0; i < sizeof(linux_letter_codes); ++i)
		if (code == linux_letter_codes[i])
			return (shift ? 'A' : 'a') + (int)i;
	if (code >= 2 && code <= 11)
	{
		static const char normal_digits[] = "1234567890";
		static const char shift_digits[] = "!@#$%^&*()";
		return shift ? shift_digits[code - 2] : normal_digits[code - 2];
	}
	switch (code)
	{
	case 103: return APP_KEY_ARROW_UP;
	case 108: return APP_KEY_ARROW_DOWN;
	case 105: return APP_KEY_ARROW_LEFT;
	case 106: return APP_KEY_ARROW_RIGHT;
	case 28: return '\n';
	case 1: return 27;
	case 14: return '\b';
	case 15: return '\t';
	case 57: return ' ';
	case 12: return shift ? '_' : '-';
	case 13: return shift ? '+' : '=';
	case 26: return shift ? '{' : '[';
	case 27: return shift ? '}' : ']';
	case 43: return shift ? '|' : '\\';
	case 39: return shift ? ':' : ';';
	case 40: return shift ? '"' : '\'';
	case 41: return shift ? '~' : '`';
	case 51: return shift ? '<' : ',';
	case 52: return shift ? '>' : '.';
	case 53: return shift ? '?' : '/';
	default: return 0;
	}
}

int usb_keyboard_poll(void (*key_handler)(int, bool, uint32_t))
{
	t_virtio_input_event event;
	int processed = 0;

	if (!key_handler)
		return 0;
	for (uint32_t i = 0; i < VIRTIO_INPUT_MAX_EVENTS; ++i)
	{
		int result = virtio_input_next(&g_keyboard, &event);
		if (result <= 0)
			return result < 0 ? result : processed;
		processed++;
		if (event.type != EV_KEY)
			continue;
		if (event.code == 29 || event.code == 42 || event.code == 56 ||
			event.code == 97 || event.code == 54 || event.code == 100 ||
			event.code == 125 || event.code == 126)
		{
			virtio_keyboard_modifier(event.code, event.value != 0);
			continue;
		}
		int key = virtio_key_to_ascii(event.code, g_keyboard_modifiers);
		if (key && event.value <= 2)
			key_handler(key, event.value != 0, g_keyboard_modifiers);
	}
	return processed;
}

int usb_control_transfer(uint8_t addr, usb_setup_t *setup, uint8_t *buffer)
{
	(void)addr;
	(void)setup;
	(void)buffer;
	return -1;
}

int usb_get_descriptor(uint8_t addr, uint8_t type, uint8_t *buffer)
{
	(void)addr;
	(void)type;
	(void)buffer;
	return -1;
}

int usb_set_address(uint8_t new_addr)
{
	(void)new_addr;
	return -1;
}
#endif
