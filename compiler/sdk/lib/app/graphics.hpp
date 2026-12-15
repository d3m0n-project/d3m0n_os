#ifndef GRAPHICS_HPP
#define GRAPHICS_HPP

#include "types.h"
#include "sys.h"
#include "stdio.hpp"
#include "font.hpp"
#include "string.hpp"
#include "stdlib.h"
#include <exception>
#include "app/parsing/png.h"

#ifndef GPU_ACCELERATION
#define GPU_ACCELERATION 0
#endif

using namespace std;


/** @brief Provides framebuffer drawing operations and text rendering. */
class Display
{
private:
	t_font	main_font;
	int		dirty_valid = 0;
	int		dirty_x = 0;
	int		dirty_y = 0;
	int		dirty_w = 0;
	int		dirty_h = 0;
	int		dirty_tracking_used = 0;

	void	draw_ellipse_points(int cx, int cy, int x, int y, uint32_t color)
	{
		this->put_pixel(cx + x, cy + y, color);
		this->put_pixel(cx - x, cy + y, color);
		this->put_pixel(cx + x, cy - y, color);
		this->put_pixel(cx - x, cy - y, color);
	}
public:
	uint8_t	*fb;
	int		pitch;
	int		w = 0;
	int		h = 0;
	Display()
	{
		if (load_font("/fonts/Inter.ttf", &this->main_font))
			throw AppException("Could not initialize main font!");
		this->w = 320;
		this->h = 480 - 32; // change according to topbar height
		if (surface_create(this->w, this->h, &this->fb, &this->pitch))
			throw AppException("Could not initialize display surface!");
	}

	/** @brief Submits the current surface to the kernel display driver. */
	void		present(void);
	/** @brief Includes a raw framebuffer write in the next accelerated present. */
	void		mark_dirty(int x, int y, int width, int height)
	{
		if (width <= 0 || height <= 0 || this->w <= 0 || this->h <= 0)
			return;

		int64_t left = x < 0 ? 0 : x;
		int64_t top = y < 0 ? 0 : y;
		int64_t right = (int64_t)x + width;
		int64_t bottom = (int64_t)y + height;
		if (right > this->w)
			right = this->w;
		if (bottom > this->h)
			bottom = this->h;
		if (left >= right || top >= bottom)
			return;
		this->dirty_tracking_used = 1;

		if (!this->dirty_valid)
		{
			this->dirty_x = (int)left;
			this->dirty_y = (int)top;
			this->dirty_w = (int)(right - left);
			this->dirty_h = (int)(bottom - top);
			this->dirty_valid = 1;
			return;
		}

		int dirty_right = this->dirty_x + this->dirty_w;
		int dirty_bottom = this->dirty_y + this->dirty_h;
		if (left < this->dirty_x)
			this->dirty_x = (int)left;
		if (top < this->dirty_y)
			this->dirty_y = (int)top;
		if (right > dirty_right)
			dirty_right = (int)right;
		if (bottom > dirty_bottom)
			dirty_bottom = (int)bottom;
		this->dirty_w = dirty_right - this->dirty_x;
		this->dirty_h = dirty_bottom - this->dirty_y;
	}
	void		mark_dirty_pixel(int x, int y)
	{
		if (x < 0 || y < 0 || x >= this->w || y >= this->h)
			return;
		this->dirty_tracking_used = 1;
		if (!this->dirty_valid)
		{
			this->dirty_x = x;
			this->dirty_y = y;
			this->dirty_w = 1;
			this->dirty_h = 1;
			this->dirty_valid = 1;
			return;
		}

		int right = this->dirty_x + this->dirty_w;
		int bottom = this->dirty_y + this->dirty_h;
		if (x < this->dirty_x)
			this->dirty_x = x;
		if (y < this->dirty_y)
			this->dirty_y = y;
		if (x >= right)
			right = x + 1;
		if (y >= bottom)
			bottom = y + 1;
		this->dirty_w = right - this->dirty_x;
		this->dirty_h = bottom - this->dirty_y;
	}

	/** @brief Writes a color to one framebuffer pixel. */
	void		put_pixel(int x, int y, uint32_t color);
	/** @brief Reads the color of one framebuffer pixel. */
	uint32_t	get_pixel(int x, int y);
	/** @brief Draws a line between two screen points. */
	void		draw_line(int x0, int y0, int x1, int y1, uint32_t color);
	/** @brief Draws a horizontal line of the requested width. */
	void		draw_hline(int x, int y, int w, uint32_t color);
	/** @brief Fills a rectangle with the requested color. */
	void		draw_rect(int x, int y, int w, int h, uint32_t color);
	/** @brief Fills a rectangle with rounded corners. */
	void		draw_rounded_rect(int x, int y, int w, int h, int radius, uint32_t color);
	/** @brief Draws a filled or outlined ellipse. */
	void		draw_ellipse(int cx, int cy, int rx, int ry, uint32_t color, int filled);
	/** @brief Draws text inside a rectangle using the selected font. */
	void		draw_text(int x, int y, int w, int h, const char *text, uint32_t color, t_font	*font);
	/** @brief Draws text at a position using the selected font size. */
	void		draw_text_at(int x, int y, int font_size, const char *text, uint32_t color, t_font *font = 0);
	/** @brief Returns the width of the widest line at the selected font size. */
	int			text_width(int font_size, const char *text, t_font *font = 0);

	/** @brief Loads an SVG from a path and draws it into the specified rectangle. */
	int			draw_svg(int x, int y, int w, int h, const char *path, uint32_t override_color = 0);
	/** @brief Loads a PNG from a path and draws it into the specified rectangle. */
	int			draw_png(int x, int y, int w, int h, char *png_buf, size_t png_buf_size, t_png_cache *cache);
	/** @brief Parses SVG data from a buffer and draws it into the specified rectangle. */
	void		draw_svg_buff(int x, int y, int w, int h, const char *data, size_t size, uint32_t override_color = 0);
};

#endif
