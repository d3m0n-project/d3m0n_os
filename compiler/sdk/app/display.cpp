#include "app/graphics.hpp"
#include "app/font.hpp"
#include "app/parsing/svg.h"

#define IS_TRANSPARENT(c)			((c & 0xFF000000) == 0x00000000)
#define BLEND_CHANNEL(f, b, a)		(((((unsigned)(f) * (a) + (unsigned)(b) * (255 - (a))) * 257) + 257) >> 16)

typedef uint64_t t_pixel_pair __attribute__((__may_alias__));

static void copy_pixel_row(uint32_t *dst, const uint32_t *src, size_t count)
{
	if (((uintptr_t)dst & 7u) == ((uintptr_t)src & 7u))
	{
		if (count && ((uintptr_t)dst & 7u))
		{
			*dst++ = *src++;
			--count;
		}
		t_pixel_pair *dst_pairs = (t_pixel_pair *)dst;
		const t_pixel_pair *src_pairs = (const t_pixel_pair *)src;
		while (count >= 2)
		{
			*dst_pairs++ = *src_pairs++;
			dst += 2;
			src += 2;
			count -= 2;
		}
	}
	while (count--)
		*dst++ = *src++;
}

void Display::present(void)
{
	int result;

#if GPU_ACCELERATION
	if (this->dirty_valid)
		result = surface_update_region(this->fb, (uint32_t)this->dirty_x,
			(uint32_t)this->dirty_y, (uint32_t)this->dirty_w, (uint32_t)this->dirty_h);
	else if (this->dirty_tracking_used)
		return;
	else
#endif
		result = surface_update(this->fb);
	if (result)
		fprintf(stderr, "Display: failed to present surface\n");
	else
		this->dirty_valid = 0;
}

int Display::draw_png(int x, int y, int w, int h, char *data, size_t data_size, t_png_cache *cache)
{
	if (w <= 0 || h <= 0 || !data || !cache)
		return 1;

	if (!cache->pixels)
	{
		if (!png_decode((unsigned char *)data, data_size, &cache->image_width, &cache->image_height, &cache->pixels))
		{
			fprintf(stderr, "draw_png: Failed to decode png, may be invalid or unsupported\n");
			return 1;
		}
		cache->alpha_class = PNG_ALPHA_UNKNOWN;
	}

	unsigned iw = cache->image_width;
	unsigned ih = cache->image_height;
	unsigned uw = (unsigned)w;
	unsigned uh = (unsigned)h;
	if (!iw || !ih)
		return 1;

	if (cache->alpha_class == PNG_ALPHA_UNKNOWN)
	{
		int opaque = 1;
		int transparent = 1;
		uint64_t pixel_count = (uint64_t)iw * ih;
		for (uint64_t i = 0; i < pixel_count; ++i)
		{
			unsigned alpha = cache->pixels[(size_t)i] >> 24;
			if (alpha != 255)
				opaque = 0;
			if (alpha != 0)
				transparent = 0;
		}
		cache->alpha_class = opaque ? PNG_ALPHA_OPAQUE
			: transparent ? PNG_ALPHA_TRANSPARENT : PNG_ALPHA_MIXED;
	}
	if (cache->alpha_class == PNG_ALPHA_TRANSPARENT)
		return 0;

	int64_t left = x < 0 ? 0 : x;
	int64_t top = y < 0 ? 0 : y;
	int64_t right = (int64_t)x + w;
	int64_t bottom = (int64_t)y + h;
	if (right > this->w)
		right = this->w;
	if (bottom > this->h)
		bottom = this->h;
	if (left >= right || top >= bottom)
		return 0;

	int draw_x = (int)left;
	int draw_y = (int)top;
	int draw_width = (int)(right - left);
	int draw_height = (int)(bottom - top);
	this->mark_dirty(draw_x, draw_y, draw_width, draw_height);
	uint32_t *framebuffer = (uint32_t *)this->fb;
	size_t pitch_pixels = (size_t)this->pitch / sizeof(uint32_t);
	if (cache->alpha_class == PNG_ALPHA_OPAQUE && iw == uw && ih == uh)
	{
		size_t source_x = (size_t)((int64_t)draw_x - x);
		size_t source_y = (size_t)((int64_t)draw_y - y);
		for (int row = 0; row < draw_height; ++row)
		{
			uint32_t *dst = framebuffer + (size_t)(draw_y + row) * pitch_pixels + draw_x;
			const uint32_t *src = cache->pixels + (source_y + (size_t)row) * iw + source_x;
			copy_pixel_row(dst, src, (size_t)draw_width);
		}
		return 0;
	}

	unsigned y_base = ih / uh;
	unsigned y_rem = ih % uh;
	unsigned source_y = (unsigned)((int64_t)draw_y - y);
	uint64_t y_rem_offset = (uint64_t)source_y * y_rem;
	unsigned y_acc = (unsigned)(y_rem_offset % uh);
	const uint32_t *src_row = cache->pixels
		+ ((size_t)source_y * y_base + (size_t)(y_rem_offset / uh)) * iw;
	if (cache->alpha_class == PNG_ALPHA_OPAQUE)
	{
		for (int row = 0; row < draw_height; ++row)
		{
			uint32_t *dst = framebuffer + (size_t)(draw_y + row) * pitch_pixels + draw_x;
			unsigned source_x = (unsigned)((int64_t)draw_x - x);
			unsigned x_base = iw / uw;
			unsigned x_rem = iw % uw;
			uint64_t x_rem_offset = (uint64_t)source_x * x_rem;
			unsigned x_acc = (unsigned)(x_rem_offset % uw);
			const uint32_t *src = src_row + (size_t)source_x * x_base
				+ (size_t)(x_rem_offset / uw);

			for (int col = 0; col < draw_width; ++col)
			{
				*dst++ = *src;
				src += x_base;
				x_acc += x_rem;
				if (x_acc >= uw)
				{
					x_acc -= uw;
					++src;
				}
			}
			src_row += (size_t)y_base * iw;
			y_acc += y_rem;
			if (y_acc >= uh)
			{
				y_acc -= uh;
				src_row += iw;
			}
		}
		return 0;
	}

	for (int row = 0; row < draw_height; ++row)
	{
		uint32_t *dst = framebuffer + (size_t)(draw_y + row) * pitch_pixels + draw_x;
		unsigned source_x = (unsigned)((int64_t)draw_x - x);
		unsigned x_base = iw / uw;
		unsigned x_rem = iw % uw;
		uint64_t x_rem_offset = (uint64_t)source_x * x_rem;
		unsigned x_acc = (unsigned)(x_rem_offset % uw);
		const uint32_t *src = src_row + (size_t)source_x * x_base
			+ (size_t)(x_rem_offset / uw);

		for (int col = 0; col < draw_width; ++col)
		{
			uint32_t color = *src;
			unsigned alpha = color >> 24;
			if (alpha)
			{
				if (alpha < 255)
				{
					uint32_t bg = *dst;
					color = 0xff000000
						| (BLEND_CHANNEL((color >> 16) & 0xff, (bg >> 16) & 0xff, alpha) << 16)
						| (BLEND_CHANNEL((color >> 8) & 0xff, (bg >> 8) & 0xff, alpha) << 8)
						| BLEND_CHANNEL(color & 0xff, bg & 0xff, alpha);
				}
				*dst = color;
			}
			++dst;
			src += x_base;
			x_acc += x_rem;
			if (x_acc >= uw)
			{
				x_acc -= uw;
				++src;
			}
		}

		src_row += (size_t)y_base * iw;
		y_acc += y_rem;
		if (y_acc >= uh)
		{
			y_acc -= uh;
			src_row += iw;
		}
	}
	return 0;
}

void	Display::put_pixel(int x, int y, uint32_t color)
{
	if (x < 0 || (uint32_t)x >= (uint32_t)this->w || y < 0 || (uint32_t)y >= (uint32_t)this->h)
		return;
	if (IS_TRANSPARENT(color))
		return;
	volatile uint32_t *framebuffer = (volatile uint32_t *)this->fb;
	framebuffer[y * (this->pitch / 4) + x] = color;
	this->mark_dirty_pixel(x, y);
}

uint32_t	Display::get_pixel(int x, int y)
{
	if (x < 0 || (uint32_t)x >= (uint32_t)this->w || y < 0 || (uint32_t)y >= (uint32_t)this->h)
		return 0;
	volatile uint32_t *framebuffer = (volatile uint32_t *)this->fb;
	return framebuffer[y * (this->pitch / 4) + x];
}

void	Display::draw_line(int x0, int y0, int x1, int y1, uint32_t color)
{
	volatile uint32_t *framebuffer = (volatile uint32_t *)this->fb;

	int dx = abs(x1 - x0);
	int dy = abs(y1 - y0);

	int sx = (x0 < x1) ? 1 : -1;
	int sy = (y0 < y1) ? 1 : -1;

	int err = dx - dy;
	this->mark_dirty(x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, dx + 1, dy + 1);
	while (true)
	{
		if (x0 >= 0 && x0 < this->w && y0 >= 0 && y0 < this->h)
			framebuffer[y0 * (this->pitch / 4) + x0] = color;

		if (x0 == x1 && y0 == y1)
			break;

		int e2 = 2 * err;
		if (e2 > -dy)
		{
			err -= dy;
			x0 += sx;
		}

		if (e2 < dx)
		{
			err += dx;
			y0 += sy;
		}
	}
}

void	Display::draw_hline(int x, int y, int w, uint32_t color)
{
	if (IS_TRANSPARENT(color))
		return;

	if (w < 0)
	{
		w = -w;
		x -= w;
	}
	this->mark_dirty(x, y, w, 1);
	int bpp = this->pitch / 4;
	uint32_t *framebuffer = (uint32_t *)this->fb;
	uint32_t *p = framebuffer + y * bpp + x;
	uint64_t pair = ((uint64_t)color << 32) | color;
	uint32_t *end = p + w;
	while (p < end && ((uintptr_t)p & 7))
		*p++ = color;
	for (; p + 1 < end; p += 2)
		*(volatile uint64_t *)(uintptr_t)p = pair;
	while (p < end)
		*p++ = color;
}

void	Display::draw_rect(int x, int y, int w, int h, uint32_t color)
{
	if (IS_TRANSPARENT(color) || w <= 0 || h <= 0 || this->w <= 0 || this->h <= 0)
		return;

	int64_t left = x < 0 ? 0 : x;
	int64_t top = y < 0 ? 0 : y;
	int64_t right = (int64_t)x + w;
	int64_t bottom = (int64_t)y + h;
	if (right > this->w)
		right = this->w;
	if (bottom > this->h)
		bottom = this->h;
	if (left >= right || top >= bottom)
		return;

	int draw_width = (int)(right - left);
	int draw_height = (int)(bottom - top);
	this->mark_dirty((int)left, (int)top, draw_width, draw_height);
	size_t pitch_pixels = (size_t)this->pitch / sizeof(uint32_t);
	uint32_t *framebuffer = (uint32_t *)this->fb;
	for (int row = 0; row < draw_height; ++row)
	{
		uint32_t *p = framebuffer + ((size_t)top + row) * pitch_pixels + (size_t)left;
		uint32_t *end = p + draw_width;
		uint64_t pair = ((uint64_t)color << 32) | color;
		if (((uintptr_t)p & 7u) && p < end)
			*p++ = color;
		volatile t_pixel_pair *pairs = (volatile t_pixel_pair *)p;
		while ((size_t)(end - p) >= 2)
		{
			*pairs++ = pair;
			p += 2;
		}
		if (p < end)
			*p = color;
	}
}

void	Display::draw_rounded_rect(int x, int y, int w, int h, int radius, uint32_t color)
{
	if (w <= 0 || h <= 0)
		return;

	if (IS_TRANSPARENT(color))
		return;
	this->mark_dirty(x, y, w, h);

	if (radius < 0)
		radius = 0;

	if (radius > w / 2)
		radius = w / 2;
	if (radius > h / 2)
		radius = h / 2;

	int x2 = x + w - 1;
	int y2 = y + h - 1;
	for (int py = y; py <= y2; py++)
	{
		for (int px = x; px <= x2; px++)
		{
			int cx = px;
			int cy = py;

			if (px < x + radius && py < y + radius)
			{
				cx = x + radius;
				cy = y + radius;
			}
			else if (px >= x2 - radius && py < y + radius)
			{
				cx = x2 - radius;
				cy = y + radius;
			}
			else if (px < x + radius && py >= y2 - radius)
			{
				cx = x + radius;
				cy = y2 - radius;
			}
			else if (px >= x2 - radius && py >= y2 - radius)
			{
				cx = x2 - radius;
				cy = y2 - radius;
			}
			else
			{
				this->put_pixel(px, py, color);
				continue;
			}

			int dx = px - cx;
			int dy = py - cy;

			if (dx * dx + dy * dy <= radius * radius)
				this->put_pixel(px, py, color);
		}
	}
}

void	Display::draw_ellipse(int cx, int cy, int rx, int ry, uint32_t color, int filled)
{
	int		x;
	int		y;
	long	rx2;
	long	ry2;
	long	two_rx2;
	long	two_ry2;
	long	d1;
	long	d2;
	long	dx;
	long	dy;

	if (rx <= 0 || ry <= 0)
		return;

	if (IS_TRANSPARENT(color))
		return;
	this->mark_dirty(cx - rx, cy - ry, 2 * rx + 1, 2 * ry + 1);

	x = 0;
	y = ry;
	rx2 = (long)rx * rx;
	ry2 = (long)ry * ry;
	two_rx2 = 2 * rx2;
	two_ry2 = 2 * ry2;

	dx = 0;
	dy = two_rx2 * y;

	// region 1
	d1 = ry2 - (rx2 * ry) + (rx2 / 4);
	while (dx < dy)
	{
		if (filled)
		{
			this->draw_hline(cx - x, cy + y, 2 * x + 1, color);
			this->draw_hline(cx - x, cy - y, 2 * x + 1, color);

			if (x != y)
			{
				this->draw_hline(cx - y, cy + x, 2 * y + 1, color);
				this->draw_hline(cx - y, cy - x, 2 * y + 1, color);
			}
		}
		else
			this->draw_ellipse_points(cx, cy, x, y, color);

		if (d1 < 0)
		{
			x++;
			dx += two_ry2;
			d1 += dx + ry2;
		}
		else
		{
			x++;
			y--;
			dx += two_ry2;
			dy -= two_rx2;
			d1 += dx - dy + ry2;
		}
	}

	// region 2
	d2 = ry2 * (x * x + x) + rx2 * (y - 1) * (y - 1) - rx2 * ry2;
	while (y >= 0)
	{
		if (filled)
		{
			this->draw_hline(cx - x, cy + y, 2 * x + 1, color);
			this->draw_hline(cx - x, cy - y, 2 * x + 1, color);
			if (x != y)
			{
				this->draw_hline(cx - y, cy + x, 2 * y + 1, color);
				this->draw_hline(cx - y, cy - x, 2 * y + 1, color);
			}
		}
		else
			this->draw_ellipse_points(cx, cy, x, y, color);

		if (d2 > 0)
		{
			y--;
			dy -= two_rx2;
			d2 += rx2 - dy;
		}
		else
		{
			y--;
			x++;
			dx += two_ry2;
			dy -= two_rx2;
			d2 += dx - dy + rx2;
		}
	}
}


typedef struct s_font_context
{
	Display	 *display;
	uint32_t	color;
} t_font_context;


#define GLYPH_CACHE_SIZE 128

typedef struct s_glyph_pixel
{
	int32_t	 		x;
	int32_t	 		y;
	uint8_t	 		coverage;
} t_glyph_pixel;

typedef struct s_glyph_entry
{
	const t_font	 *font;
	uint16_t		 glyph;
	int			  	size;
	t_glyph_pixel	*pixels;
	uint32_t		 count;
	uint32_t		 capacity;
	uint8_t		 	 valid;
} t_glyph_entry;

typedef struct s_glyph_capture
{
	t_glyph_entry   *entry;
	int				 origin_x;
	int				 origin_y;
	int				 failed;
} t_glyph_capture;

static t_glyph_entry g_glyph_cache[GLYPH_CACHE_SIZE] = {};
static uint32_t g_glyph_cache_next = 0;


static inline uint32_t blend_channel(uint32_t fg, uint32_t bg, uint32_t a, uint32_t ia)
{
	uint32_t v = fg * a + bg * ia;
	return (v + 1 + (v >> 8)) >> 8;
}


static inline void blend_font_pixel(Display *display, uint32_t fg, int x, int y, uint8_t coverage)
{
	if (!coverage)
		return;

	if (x < 0 || y < 0 || x >= display->w || y >= display->h)
		return;

	volatile uint32_t *fb = (volatile uint32_t *)display->fb;

	uint32_t index = (uint32_t)y * (display->pitch / 4) + (uint32_t)x;
	uint32_t bg = fb[index];

	uint32_t a = coverage;
	uint32_t ia = 255 - a;

	uint32_t r = blend_channel((fg >> 16) & 255, (bg >> 16) & 255, a, ia);
	uint32_t g = blend_channel((fg >> 8) & 255, (bg >> 8) & 255, a, ia);
	uint32_t b = blend_channel(fg & 255, bg & 255, a, ia);
	fb[index] = 0xFF000000 | (r << 16) | (g << 8) | b;
	display->mark_dirty_pixel(x, y);
}


static void font_pixel(void *context, int x, int y, uint8_t coverage)
{
	t_font_context *fc = (t_font_context *)context;
	blend_font_pixel(fc->display, fc->color, x, y, coverage);
}


static t_glyph_entry *find_cached_glyph(const t_font *font, uint16_t glyph, int size)
{
	for (uint32_t i = 0; i < GLYPH_CACHE_SIZE; i++)
	{
		t_glyph_entry *e = &g_glyph_cache[i];

		if (e->valid && e->font == font && e->glyph == glyph && e->size == size)
			return e;
	}
	return NULL;
}

static void capture_glyph_pixel(void *context, int x, int y, uint8_t coverage)
{
	t_glyph_capture *capture = (t_glyph_capture *)context;
	if (!coverage || capture->failed)
		return;

	t_glyph_entry *e = capture->entry;
	if (e->count >= e->capacity)
	{
		uint32_t new_capacity = e->capacity ? e->capacity * 2 : 128;
		if (new_capacity < e->capacity || new_capacity > SIZE_MAX / sizeof(t_glyph_pixel))
		{
			capture->failed = 1;
			return;
		}

		t_glyph_pixel *new_pixels = (t_glyph_pixel *)realloc(e->pixels, (size_t)new_capacity * sizeof(t_glyph_pixel));
		if (!new_pixels)
		{
			capture->failed = 1;
			return;
		}

		e->pixels = new_pixels;
		e->capacity = new_capacity;
	}

	t_glyph_pixel *p = &e->pixels[e->count++];
	p->x = x - capture->origin_x;
	p->y = y - capture->origin_y;
	p->coverage = coverage;
}

void clear_glyph_cache(void)
{
	for (uint32_t i = 0; i < GLYPH_CACHE_SIZE; i++)
	{
		free(g_glyph_cache[i].pixels);
		memset(&g_glyph_cache[i], 0, sizeof(g_glyph_cache[i]));
	}
	g_glyph_cache_next = 0;
}

static t_glyph_entry *allocate_glyph_entry(void)
{
	t_glyph_entry *e = &g_glyph_cache[g_glyph_cache_next];
	g_glyph_cache_next++;

	if (g_glyph_cache_next >= GLYPH_CACHE_SIZE)
		g_glyph_cache_next = 0;

	free(e->pixels);
	memset(e, 0, sizeof(*e));
	return e;
}


static void draw_cached_glyph(t_font_context *fc, const t_font *font, uint16_t glyph, int x, int baseline, int size)
{
	t_glyph_entry *e = find_cached_glyph(font, glyph, size);
	if (!e)
	{
		e = allocate_glyph_entry();

		e->font = font;
		e->glyph = glyph;
		e->size = size;

		t_glyph_capture capture;

		capture.entry = e;
		capture.origin_x = x;
		capture.origin_y = baseline;
		capture.failed = 0;

		ttf_render_glyph(font, glyph, x, baseline, size, size, capture_glyph_pixel, &capture);
		if (capture.failed)
		{
			free(e->pixels);
			memset(e, 0, sizeof(*e));
			ttf_render_glyph(font, glyph, x, baseline, size, size, font_pixel, fc);
			return;
		}

		e->valid = 1;
	}


	uint32_t fg = fc->color;
	for (uint32_t i = 0; i < e->count; i++)
	{
		const t_glyph_pixel *p = &e->pixels[i];
		blend_font_pixel(fc->display, fg, x + p->x, baseline + p->y, p->coverage);
	}
}

void Display::draw_text(int x, int y, int w, int h, const char *text, uint32_t color, t_font *font)
{
	t_font_context font_context;

	if (IS_TRANSPARENT(color) || !text)
		return;

	if (!font)
		font = &main_font;

	if (!font || !font->data || !font->units_per_em || h <= 0)
		return;

	int cursor_x = x;
	int cursor_y = y;
	int line_height = h;

	int baseline = y + ((int)font->ascender * h) / (font->ascender - font->descender);
	(void)w;

	font_context.display = this;
	font_context.color = color;
	for (uint32_t i = 0; text[i]; i++)
	{
		if (text[i] == '\n')
		{
			cursor_x = x;
			cursor_y += line_height;
			baseline = cursor_y + ((int)font->ascender * h) / (font->ascender - font->descender);

			continue;
		}

		uint8_t codepoint = (uint8_t)text[i];
		uint16_t glyph = ttf_glyph_for_codepoint(font, codepoint);
		draw_cached_glyph(&font_context, font, glyph, cursor_x, baseline, h);
		cursor_x += (ttf_glyph_advance(font, glyph) * h) / font->units_per_em;
	}
}


static int text_width_for_size(const char *text, int font_size, t_font *font)
{
	if (!text || !font || !font->data || !font->units_per_em || font_size <= 0)
		return 0;

	int line_width = 0;
	int max_width = 0;

	for (uint32_t i = 0; text[i]; i++)
	{
		if (text[i] == '\n')
		{
			if (line_width > max_width)
				max_width = line_width;

			line_width = 0;
			continue;
		}

		uint16_t glyph = ttf_glyph_for_codepoint(font, (uint8_t)text[i]);
		line_width += (ttf_glyph_advance(font, glyph) * font_size) / font->units_per_em;
	}

	if (line_width > max_width)
		max_width = line_width;

	return max_width;
}

int Display::text_width(int font_size, const char *text, t_font *font)
{
	if (!font)
		font = &main_font;

	return text_width_for_size(text, font_size, font);
}


void	Display::draw_text_at(int x, int y, int font_size, const char *text, uint32_t color, t_font *font)
{
	if (IS_TRANSPARENT(color))
		return;

	if (!font)
		font = &main_font;

	int width = text_width_for_size(text, font_size, font);
	if (width <= 0)
		return;

	draw_text(x, y, width, font_size, text, color, font);
}
