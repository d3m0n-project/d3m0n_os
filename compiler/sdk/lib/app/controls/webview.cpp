#include "app/controls/WebView.hpp"
#include "webrender.hpp"

WebView::WebView() : url(), html_contents(), html_engine(0), render_target(0) {}

WebView::~WebView()
{
	delete this->html_engine;
	delete this->render_target;
}

bool WebView::load_url(const char *address)
{
	if (!address || string(address).find("file://") != 0)
		return false;

	this->url = address;
	const char *path = address + 7;
	int fd = open(path, O_READ);
	if (fd < 0)
		return false;

	int length = lseek(fd, 0, SEEK_END);
	if (length < 0 || lseek(fd, 0, SEEK_SET) < 0)
	{
		close(fd);
		return false;
	}

	char *contents = new char[static_cast<size_t>(length) + 1];
	int offset = 0;
	while (offset < length)
	{
		int amount = read(fd, contents + offset, static_cast<uint32_t>(length - offset));
		if (amount <= 0)
		{
			delete[] contents;
			close(fd);
			return false;
		}
		offset += amount;
	}
	close(fd);
	contents[length] = '\0';

	this->html_contents = contents;
	delete[] contents;
	delete this->html_engine;
	this->html_engine = 0;
	return true;
}

string WebView::get_title(void) const
{
	return this->html_engine ? this->html_engine->get_website_information().title : string();
}

void WebView::draw(Display *display)
{
	if (!display || this->html_contents.empty())
		return;

	if (!this->render_target)
		this->render_target = new Rect();
	this->render_target->location = computed_location;
	this->render_target->width = Size(computed_width > 0 ? computed_width : 320);
	this->render_target->height = Size(computed_height > 0 ? computed_height : 200);
	if (!this->html_engine)
	{
		this->html_engine = new WebRender(this->render_target, display);
		if (this->html_engine->load(this->html_contents.c_str()) != 0)
		{
			delete this->html_engine;
			this->html_engine = 0;
			return;
		}
	}
	else
		this->html_engine->set_target(this->render_target);
	this->html_engine->render();
}
