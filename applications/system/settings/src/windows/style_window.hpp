#pragma once

#include "settings_window.hpp"

#ifndef SYS_SET_CONFIG
#define SYS_SET_CONFIG 29
#endif

#define MAX_WALLPAPERS			12
#define WALLPAPER_COLUMNS		3
#define WALLPAPER_TILE_WIDTH	94
#define WALLPAPER_TILE_HEIGHT	72
#define WALLPAPER_TILE_GAP		4

class StyleWindow : public SettingsWindow
{
	Rect theme_row, clock_row, back, wallpaper_tiles[MAX_WALLPAPERS];
	Image wallpaper_previews[MAX_WALLPAPERS];
	Text title, theme_label, clock_label, back_label, wallpaper_labels[MAX_WALLPAPERS];
	Switch theme_switch, clock_switch;
	char wallpaper_names[MAX_WALLPAPERS][64];
	int wallpaper_count;
	int selected_wallpaper;

	static int setting(const char *key)
	{
		t_config_value value = {};
		return query_config(key, &value) == 0 && value.type == CONFIG_QUERY_INTEGER ? value.value.integer : 0;
	}

	static void save(const char *key, bool enabled)
	{
		char value[2] = { enabled ? '1' : '0', '\0' };
		syscall(SYS_SET_CONFIG, (uint32_t)key, (uint32_t)value, 0, 0);
	}

	static bool has_suffix(const char *value, const char *suffix)
	{
		size_t value_length = strlen(value);
		size_t suffix_length = strlen(suffix);
		return value_length >= suffix_length && !strcasecmp(value + value_length - suffix_length, suffix);
	}

	static void copy_name(char *destination, size_t capacity, const char *source)
	{
		if (!capacity)
			return;
		strlcpy(destination, source, capacity);
	}

	void save_wallpaper(int index)
	{
		if (index < 0 || index >= wallpaper_count)
			return;
		char value[64];
		copy_name(value, sizeof(value), wallpaper_names[index]);
		if (has_suffix(value, ".svg"))
			value[strlen(value) - 4] = 0;
		syscall(SYS_SET_CONFIG, (uint32_t)"wallpaper", (uint32_t)value, 0, 0);
		selected_wallpaper = index;
		for (int i = 0; i < wallpaper_count; ++i)
			wallpaper_tiles[i].bg_color = i == selected_wallpaper ? Color(255, 180, 0) : Color(40, 40, 40);
	}

	void load_wallpapers()
	{
		wallpaper_count = 0;
		selected_wallpaper = -1;
		t_config_value configured = {};
		const char *current = 0;
		if (query_config("wallpaper", &configured) == 0 && configured.type == CONFIG_QUERY_STRING)
			current = configured.value.string;

		uint32_t entries_buffer[4096 / sizeof(uint32_t)];
		int count = getdents("/wallpapers", (char **)entries_buffer, sizeof(entries_buffer));
		if (count < 0)
			return;

		char **entries = (char **)entries_buffer;
		for (int i = 0; i < count && wallpaper_count < MAX_WALLPAPERS; ++i)
		{
			const char *entry = entries[i];
			if (!strcmp(entry, ".") || !strcmp(entry, "..") ||
				(!has_suffix(entry, ".svg") && !has_suffix(entry, ".bmp")))
				continue;

			char path[128] = "/wallpapers/";
			if (strlen(path) + strlen(entry) + 1 >= sizeof(path))
				continue;
			strcat(path, entry);
			int fd = open(path, O_READ);
			if (fd < 0)
				continue;
			close(fd);

			int index = wallpaper_count++;
			copy_name(wallpaper_names[index], sizeof(wallpaper_names[index]), entry);
			wallpaper_previews[index].source = path;
			wallpaper_previews[index].location = Point(6, 4);
			wallpaper_previews[index].width = Size(WALLPAPER_TILE_WIDTH - 12);
			wallpaper_previews[index].height = Size(50);
			wallpaper_labels[index].location = Point(4, 56);
			wallpaper_labels[index].width = Size(WALLPAPER_TILE_WIDTH - 8);
			wallpaper_labels[index].height = Size(12);
			wallpaper_labels[index].font_size = 7;
			wallpaper_labels[index].text_align = ANCHOR_CENTER_X;
			wallpaper_labels[index].content = entry;

			wallpaper_tiles[index].location = Point(
				13 + (index % WALLPAPER_COLUMNS) * (WALLPAPER_TILE_WIDTH + WALLPAPER_TILE_GAP),
				36 + (index / WALLPAPER_COLUMNS) * (WALLPAPER_TILE_HEIGHT + WALLPAPER_TILE_GAP)
			);
			wallpaper_tiles[index].width = Size(WALLPAPER_TILE_WIDTH);
			wallpaper_tiles[index].height = Size(WALLPAPER_TILE_HEIGHT);
			wallpaper_tiles[index].bg_color = Color(40, 40, 40);
			wallpaper_tiles[index].on_click = [this, index](event_t *, Control *) { save_wallpaper(index); };
			wallpaper_tiles[index].add_control(&wallpaper_previews[index]);
			wallpaper_tiles[index].add_control(&wallpaper_labels[index]);
			add_control(&wallpaper_tiles[index]);

			if (current)
			{
				bool matches = !strcasecmp(current, entry);
				if (!matches && has_suffix(entry, ".svg"))
				{
					char stem[64];
					copy_name(stem, sizeof(stem), entry);
					stem[strlen(stem) - 4] = 0;
					matches = !strcasecmp(current, stem);
				}
				if (matches)
					selected_wallpaper = index;
			}
		}

		for (int i = 0; i < wallpaper_count; ++i)
			wallpaper_tiles[i].bg_color = i == selected_wallpaper ? Color(255, 180, 0) : Color(40, 40, 40);
	}

public:
	StyleWindow() : SettingsWindow("Wallpaper & Style"), wallpaper_count(0), selected_wallpaper(-1)
	{
		this->bg_color = Color(0, 0, 0);

		SettingsLayout::place(title, 16, 2, 288, 32);
		SettingsLayout::style_text(title, "Wallpaper & Style", 14);
		load_wallpapers();
		int wallpaper_rows = (wallpaper_count + WALLPAPER_COLUMNS - 1) / WALLPAPER_COLUMNS;
		int options_y = 36 + wallpaper_rows * (WALLPAPER_TILE_HEIGHT + WALLPAPER_TILE_GAP) + 4;
		SettingsLayout::place(theme_row, 16, options_y, 288, 48);

		this->theme_row.bg_color = Color(40, 40, 40);

		SettingsLayout::place(theme_label, 28, options_y, 210, 48);
		SettingsLayout::style_text(theme_label, "Light Theme", 10);
		SettingsLayout::place(theme_switch, 254, options_y + 12, 40, 24);

		this->theme_switch.color = Color(255, 180, 0);
		this->theme_switch.bg_color = Color(100, 100, 100);
		this->theme_switch.checked = setting("theme") != 0;
		this->theme_switch.on_click = [this](event_t *, Control *) { theme_switch.checked = !theme_switch.checked; save("theme", theme_switch.checked); };

		SettingsLayout::place(clock_row, 16, options_y + 56, 288, 48);
		this->clock_row.bg_color = Color(40, 40, 40);
		SettingsLayout::place(clock_label, 28, options_y + 56, 210, 48);
		SettingsLayout::style_text(clock_label, "Use 24h clock", 10);
		SettingsLayout::place(clock_switch, 254, options_y + 68, 40, 24);

		this->clock_switch.color = Color(255, 180, 0);
		this->clock_switch.bg_color = Color(100, 100, 100);
		this->clock_switch.checked = setting("time_mode") != 0;
		this->clock_switch.on_click = [this](event_t *, Control *) { clock_switch.checked = !clock_switch.checked; save("time_mode", clock_switch.checked); };


		SettingsLayout::place(back, 12, 0, 26, 36);
		this->back.bg_color = Color(0, 0, 0, 0);
		this->back.on_click = [this](event_t *, Control *) { return_to_parent(); };
		SettingsLayout::place(back_label, 16, 0, 26, 36);
		SettingsLayout::style_text(back_label, "<", 9);

		add_control(&title);
		add_control(&back);
		add_control(&back_label);
		add_control(&theme_row);
		add_control(&theme_label);
		add_control(&theme_switch);
		add_control(&clock_row);
		add_control(&clock_label);
		add_control(&clock_switch);
	}
};
