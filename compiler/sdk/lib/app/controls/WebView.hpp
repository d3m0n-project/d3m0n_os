#ifndef WEBVIEW_HPP
#define WEBVIEW_HPP

#include "helpers.hpp"

class WebRender;
class Rect;

/** @brief Control that displays web content from a URL. */
class WebView : public Control
{
private:
	string		url;
	string		html_contents;
public:
	WebRender	*html_engine;
	Rect		*render_target;

	WebView();
	~WebView() override;

	/** @brief Loads and verify an url to the webview. */
	bool	load_url(const char *address);
	string	get_title(void) const;
	/** @brief Loads an url to the webview. */
	string	get_url(void) { return this->url; }

	/** @brief Draws this control and, where applicable, its child controls. */
	void	draw(Display *display) override;



	// definitions moved to webview.cpp dependency to avoid circular includes.
};
#endif
