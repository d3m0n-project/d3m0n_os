#pragma once

#include "app.hpp"
#include "app/color.hpp"

class MainWindow : public Window
{
private:
	Rect		rect1;
	Text		text1;
	WebView		webview;
public:
	MainWindow(void): Window("Web Browser", Size(320), Size(480 - TOPBAR_HEIGHT)) {
		rect1.location = Point(0, 0);
		rect1.bg_color = Color(0xFFFF0000);
		rect1.width = this->width;
		rect1.height = Size(50);
		rect1.on_click = [this](event_t *e, Control *c) { (void)e, (void)c, exit(0); };

		text1.location = Point(10, 10);
		text1.color = Color(0xFFFFFFFF);
		text1.content = "";
		text1.font_size = 12;


		webview.location = Point(0, 50);
		webview.width = this->width;
		webview.height = Size(480 - 32 - 50);
		if (!webview.load_url("file:///test.html"))
		{
			text1.content = "Could not load url";
			webview.bg_color = Color(255, 0, 0);
		}
		else
		{
			text1.content = webview.get_title();
		}




		this->add_control(&rect1);
		this->add_control(&text1);
		// this->add_control(&webview);
	};
};
