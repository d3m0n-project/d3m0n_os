#ifndef WEBVIEW_HPP
#define WEBVIEW_HPP

#include "helpers.hpp"
#include "../../../app/webrender/webrender.hpp"

/** @brief Control that displays web content from a URL. */
class WebView : public Control
{
public:
	string		url;
	WebRender	html_engine;

	WebView() : url()
	{
		Rect target;
		target.width = Size(320);
		target.height = Size(200);
		html_engine.load("<body><p>Hello World!</p><h1>test</h1></body>", target);
	}
	/** @brief Draws this control and, where applicable, its child controls. */
	void draw(Display *display) override
	{
		(void)display;
	}
};
#endif
