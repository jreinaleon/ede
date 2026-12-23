// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The engine of ede-web: WPE WebKit 2.54 with a WPEPlatform of our own. WebKit draws each
// page into a shared memory buffer, the FLTK widget shows it and sends back the pointer and
// the keyboard as WPE events. The GLib main loop WebKit needs is run from the FLTK one.
// No EGL or DRM is offered on purpose: the pixels always come in memory we can read.

#include <edelib/Nls.h>
#include <config.h>

#include "engine.h"

#include <FL/Fl.H>
#include <FL/Fl_Image.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace web {
namespace {

class WpePage;

// ---- the GLib main loop inside the FLTK one ----

std::vector<GPollFD> watched;

void wake(FL_SOCKET, void *) {}
void wake_timer(void *) {}

// Called by FLTK before each wait: does what GLib has ready and tells FLTK what to wake for
void pump(void *) {
	static bool busy = false;
	if (busy) return;
	busy = true;
	GMainContext *context = g_main_context_default();
	for (const GPollFD &p : watched) Fl::remove_fd(p.fd);
	Fl::remove_timeout(wake_timer);

	bool more = false;
	for (int i = 0; i < 100; i++) {
		more = g_main_context_iteration(context, FALSE);
		if (!more) break;
	}

	int priority = 0, timeout = -1;
	g_main_context_prepare(context, &priority);
	int n = g_main_context_query(context, priority, &timeout, watched.data(), int(watched.size()));
	while (n > int(watched.size())) {
		watched.resize(std::size_t(n));
		n = g_main_context_query(context, priority, &timeout, watched.data(), n);
	}
	watched.resize(std::size_t(n));
	for (const GPollFD &p : watched) {
		int when = 0;
		if (p.events & G_IO_IN) when |= FL_READ;
		if (p.events & G_IO_OUT) when |= FL_WRITE;
		if (when) Fl::add_fd(p.fd, when, wake);
	}
	if (more) timeout = 0;
	if (timeout >= 0) Fl::add_timeout(timeout / 1000.0, wake_timer);
	busy = false;
}

// ---- the clipboard ----

WPEClipboard *clipboard = nullptr;
bool pasting = false;  // the text comes from the system: not to be copied back to it

void set_web_clipboard(const char *text, int length) {
	if (!clipboard) return;
	const std::string copy(text, std::size_t(std::max(0, length)));
	WPEClipboardContent *content = wpe_clipboard_content_new();
	wpe_clipboard_content_set_text(content, copy.c_str());
	pasting = true;
	wpe_clipboard_set_content(clipboard, content);
	pasting = false;
	wpe_clipboard_content_unref(content);
}

#define EDE_TYPE_WEB_CLIPBOARD (ede_web_clipboard_get_type())
G_DECLARE_FINAL_TYPE(EdeWebClipboard, ede_web_clipboard, EDE, WEB_CLIPBOARD, WPEClipboard)
struct _EdeWebClipboard {
	WPEClipboard parent;
};
G_DEFINE_TYPE(EdeWebClipboard, ede_web_clipboard, WPE_TYPE_CLIPBOARD)

void ede_web_clipboard_changed(WPEClipboard *self, GPtrArray *formats, gboolean local,
                               WPEClipboardContent *content) {
	WPE_CLIPBOARD_CLASS(ede_web_clipboard_parent_class)->changed(self, formats, local, content);
	if (!local || pasting || !content) return;
	// the page copied something: to the clipboard of the desktop
	if (const char *text = wpe_clipboard_content_get_text(content))
		Fl::copy(text, int(std::strlen(text)), 1);
}

void ede_web_clipboard_class_init(EdeWebClipboardClass *klass) {
	WPE_CLIPBOARD_CLASS(klass)->changed = ede_web_clipboard_changed;
}
void ede_web_clipboard_init(EdeWebClipboard *) {}

// ---- the WPE platform ----

#define EDE_TYPE_WEB_VIEW (ede_web_view_get_type())
G_DECLARE_FINAL_TYPE(EdeWebView, ede_web_view, EDE, WEB_VIEW, WPEView)
struct _EdeWebView {
	WPEView parent;
	WpePage *page;
};
G_DEFINE_TYPE(EdeWebView, ede_web_view, WPE_TYPE_VIEW)

#define EDE_TYPE_WEB_TOPLEVEL (ede_web_toplevel_get_type())
G_DECLARE_FINAL_TYPE(EdeWebToplevel, ede_web_toplevel, EDE, WEB_TOPLEVEL, WPEToplevel)
struct _EdeWebToplevel {
	WPEToplevel parent;
};
G_DEFINE_TYPE(EdeWebToplevel, ede_web_toplevel, WPE_TYPE_TOPLEVEL)

#define EDE_TYPE_WEB_DISPLAY (ede_web_display_get_type())
G_DECLARE_FINAL_TYPE(EdeWebDisplay, ede_web_display, EDE, WEB_DISPLAY, WPEDisplay)
struct _EdeWebDisplay {
	WPEDisplay parent;
};
G_DEFINE_TYPE(EdeWebDisplay, ede_web_display, WPE_TYPE_DISPLAY)

// ---- one page ----

Fl_Cursor cursor_for(const char *name) {
	const std::string n = name ? name : "";
	if (n == "pointer") return FL_CURSOR_HAND;
	if (n == "text" || n == "vertical-text") return FL_CURSOR_INSERT;
	if (n == "wait") return FL_CURSOR_WAIT;
	if (n == "crosshair") return FL_CURSOR_CROSS;
	if (n == "move" || n == "grab" || n == "grabbing" || n == "all-scroll") return FL_CURSOR_MOVE;
	if (n == "help") return FL_CURSOR_HELP;
	if (n == "ns-resize" || n == "row-resize" || n == "n-resize" || n == "s-resize") return FL_CURSOR_NS;
	if (n == "ew-resize" || n == "col-resize" || n == "e-resize" || n == "w-resize") return FL_CURSOR_WE;
	if (n == "none") return FL_CURSOR_NONE;
	return FL_CURSOR_DEFAULT;
}

// The label of a context menu entry of WebKit, in the language of the desktop
std::string menu_label(WebKitContextMenuItem *item) {
	switch (webkit_context_menu_item_get_stock_action(item)) {
	case WEBKIT_CONTEXT_MENU_ACTION_OPEN_LINK: return _("Open Link");
	case WEBKIT_CONTEXT_MENU_ACTION_OPEN_LINK_IN_NEW_WINDOW: return _("Open Link in New Tab");
	case WEBKIT_CONTEXT_MENU_ACTION_DOWNLOAD_LINK_TO_DISK: return _("Download Linked File");
	case WEBKIT_CONTEXT_MENU_ACTION_COPY_LINK_TO_CLIPBOARD: return _("Copy Link Address");
	case WEBKIT_CONTEXT_MENU_ACTION_OPEN_IMAGE_IN_NEW_WINDOW: return _("Open Image in New Tab");
	case WEBKIT_CONTEXT_MENU_ACTION_DOWNLOAD_IMAGE_TO_DISK: return _("Save Image");
	case WEBKIT_CONTEXT_MENU_ACTION_COPY_IMAGE_TO_CLIPBOARD: return _("Copy Image");
	case WEBKIT_CONTEXT_MENU_ACTION_OPEN_FRAME_IN_NEW_WINDOW: return _("Open Frame in New Tab");
	case WEBKIT_CONTEXT_MENU_ACTION_GO_BACK: return _("Back");
	case WEBKIT_CONTEXT_MENU_ACTION_GO_FORWARD: return _("Forward");
	case WEBKIT_CONTEXT_MENU_ACTION_STOP: return _("Stop");
	case WEBKIT_CONTEXT_MENU_ACTION_RELOAD: return _("Reload");
	case WEBKIT_CONTEXT_MENU_ACTION_COPY: return _("Copy");
	case WEBKIT_CONTEXT_MENU_ACTION_CUT: return _("Cut");
	case WEBKIT_CONTEXT_MENU_ACTION_PASTE: return _("Paste");
	default: break;
	}
	const char *title = webkit_context_menu_item_get_title(item);
	std::string out = title ? title : "";
	out.erase(std::remove(out.begin(), out.end(), '_'), out.end());  // mnemonic marks
	// entries WebKit has no stock action for
	if (out == "Select All") return _("Select All");
	if (out == "Delete") return _("Delete");
	return out;
}

class WpePage : public Page {
public:
	WpePage(int x, int y, int w, int h, Host &host, WPEDisplay *display, WebKitNetworkSession *session,
	        WebKitSettings *settings, WebKitWebView *related)
	    : Page(x, y, w, h), host_(host) {
		if (related)
			// the display comes with the related view
			web_ = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "related-view", related, "settings", settings,
			                                    nullptr));
		else
			web_ = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", display, "network-session",
			                                    session, "settings", settings, nullptr));
		view_ = webkit_web_view_get_wpe_view(web_);
		if (EDE_IS_WEB_VIEW(view_)) EDE_WEB_VIEW(view_)->page = this;
		connect_signals();
		size_view();
		wpe_view_map(view_);
	}

	~WpePage() override {
		g_signal_handlers_disconnect_by_data(web_, this);
		if (EDE_IS_WEB_VIEW(view_)) EDE_WEB_VIEW(view_)->page = nullptr;
		drop_menu_actions();
		g_object_unref(web_);
	}

	WebKitWebView *web() const { return web_; }

	// ---- Page ----
	void load(const std::string &uri) override { webkit_web_view_load_uri(web_, uri.c_str()); }
	void load_html(const std::string &html, const std::string &base) override {
		webkit_web_view_load_html(web_, html.c_str(), base.empty() ? nullptr : base.c_str());
	}
	void back() override { webkit_web_view_go_back(web_); }
	void forward() override { webkit_web_view_go_forward(web_); }
	void reload() override { webkit_web_view_reload(web_); }
	void stop() override { webkit_web_view_stop_loading(web_); }
	bool can_back() const override { return webkit_web_view_can_go_back(web_); }
	bool can_forward() const override { return webkit_web_view_can_go_forward(web_); }
	bool loading() const override { return webkit_web_view_is_loading(web_); }
	double progress() const override { return webkit_web_view_get_estimated_load_progress(web_); }
	std::string title() const override { return text(webkit_web_view_get_title(web_)); }
	std::string uri() const override { return text(webkit_web_view_get_uri(web_)); }
	bool secure() const override {
		GTlsCertificate *certificate = nullptr;
		GTlsCertificateFlags errors = GTlsCertificateFlags(0);
		return webkit_web_view_get_tls_info(web_, &certificate, &errors) && errors == 0;
	}
	void zoom(double factor) override { webkit_web_view_set_zoom_level(web_, factor); }
	void find(const std::string &what, bool forward) override {
		WebKitFindController *finder = webkit_web_view_get_find_controller(web_);
		if (what.empty()) {
			webkit_find_controller_search_finish(finder);
			sought_.clear();
		} else if (what != sought_) {
			sought_ = what;
			webkit_find_controller_search(finder, what.c_str(),
			                              WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND,
			                              G_MAXUINT);
		} else if (forward)
			webkit_find_controller_search_next(finder);
		else
			webkit_find_controller_search_previous(finder);
	}
	void edit(const char *command) override {
		if (std::strcmp(command, "Paste") == 0) Fl::paste(*this, 1);
		webkit_web_view_execute_editing_command(web_, command);
	}

	// ---- the platform ----
	void show_buffer(WPEBuffer *buffer) {
		if (!WPE_IS_BUFFER_SHM(buffer)) return;
		WPEBufferSHM *shm = WPE_BUFFER_SHM(buffer);
		const int bw = wpe_buffer_get_width(buffer), bh = wpe_buffer_get_height(buffer);
		const std::size_t stride = wpe_buffer_shm_get_stride(shm);
		gsize size = 0;
		const auto *data = static_cast<const std::uint8_t *>(g_bytes_get_data(wpe_buffer_shm_get_data(shm), &size));
		if (bw <= 0 || bh <= 0 || bw > 16384 || bh > 16384 || stride < std::size_t(bw) * 4 ||
		    size < stride * std::size_t(bh - 1) + std::size_t(bw) * 4)
			return;
		pixels_.resize(std::size_t(bw) * std::size_t(bh) * 3);
		std::uint8_t *out = pixels_.data();
		for (int row = 0; row < bh; row++) {
			const std::uint8_t *in = data + stride * std::size_t(row);
			for (int col = 0; col < bw; col++, in += 4, out += 3) {
				out[0] = in[2];
				out[1] = in[1];
				out[2] = in[0];
			}
		}
		pixel_w_ = bw;
		pixel_h_ = bh;
		redraw();
	}
	void cursor(const char *name) {
		cursor_ = cursor_for(name);
		if (Fl::belowmouse() == this && window()) window()->cursor(cursor_);
	}
	void fullscreen(bool on) { host_.fullscreen(*this, on); }

	// ---- the widget ----
	void draw() override {
		fl_push_clip(x(), y(), w(), h());
		fl_color(FL_WHITE);
		fl_rectf(x(), y(), w(), h());
		if (pixel_w_) {
			const double s = scale_ > 0 ? scale_ : 1;
			Fl_RGB_Image image(pixels_.data(), pixel_w_, pixel_h_, 3);
			image.scale(int(pixel_w_ / s + 0.5), int(pixel_h_ / s + 0.5), 0, 1);
			image.draw(x(), y());
		}
		fl_pop_clip();
	}

	void resize(int X, int Y, int W, int H) override {
		Page::resize(X, Y, W, H);
		size_view();
	}

	void show() override {
		Page::show();
		size_view();
		wpe_view_set_visible(view_, TRUE);
		wpe_view_map(view_);
	}
	// a hidden tab paints nothing
	void hide() override {
		Page::hide();
		wpe_view_focus_out(view_);
		wpe_view_set_visible(view_, FALSE);
		wpe_view_unmap(view_);
	}

	int handle(int event) override;

private:
	static std::string text(const char *s) { return s ? s : ""; }

	void size_view() {
		if (!view_) return;
		WPEToplevel *toplevel = wpe_view_get_toplevel(view_);
		const Fl_Window *win = window();
		const double s = win ? Fl::screen_scale(const_cast<Fl_Window *>(win)->screen_num()) : 1;
		if (toplevel) {
			if (s != scale_) wpe_toplevel_scale_changed(toplevel, s);
			wpe_toplevel_resized(toplevel, w(), h());
		}
		scale_ = s;
		wpe_view_resized(view_, w(), h());
	}

	std::uint32_t now() const { return std::uint32_t(g_get_monotonic_time() / 1000); }

	static WPEModifiers modifiers() {
		int m = 0;
		if (Fl::event_state(FL_CTRL)) m |= WPE_MODIFIER_KEYBOARD_CONTROL;
		if (Fl::event_state(FL_SHIFT)) m |= WPE_MODIFIER_KEYBOARD_SHIFT;
		if (Fl::event_state(FL_ALT)) m |= WPE_MODIFIER_KEYBOARD_ALT;
		if (Fl::event_state(FL_META)) m |= WPE_MODIFIER_KEYBOARD_META;
		if (Fl::event_state(FL_CAPS_LOCK)) m |= WPE_MODIFIER_KEYBOARD_CAPS_LOCK;
		if (Fl::event_state(FL_BUTTON1)) m |= WPE_MODIFIER_POINTER_BUTTON1;
		if (Fl::event_state(FL_BUTTON2)) m |= WPE_MODIFIER_POINTER_BUTTON2;
		if (Fl::event_state(FL_BUTTON3)) m |= WPE_MODIFIER_POINTER_BUTTON3;
		return WPEModifiers(m);
	}

	void send(WPEEvent *event) {
		wpe_view_event(view_, event);
		wpe_event_unref(event);
	}

	void button_event(WPEEventType type) {
		const int b = Fl::event_button();
		const guint button = b == FL_MIDDLE_MOUSE ? WPE_BUTTON_MIDDLE
		                     : b == FL_RIGHT_MOUSE ? WPE_BUTTON_SECONDARY
		                     : b == FL_LEFT_MOUSE  ? WPE_BUTTON_PRIMARY
		                                           : guint(b);
		const double px = Fl::event_x() - x(), py = Fl::event_y() - y();
		const guint count =
		    type == WPE_EVENT_POINTER_DOWN ? wpe_view_compute_press_count(view_, px, py, button, now()) : 0;
		send(wpe_event_pointer_button_new(type, view_, WPE_INPUT_SOURCE_MOUSE, now(), modifiers(), button, px,
		                                  py, count));
	}

	void move_event(WPEEventType type) {
		send(wpe_event_pointer_move_new(type, view_, WPE_INPUT_SOURCE_MOUSE, now(), modifiers(),
		                                Fl::event_x() - x(), Fl::event_y() - y(), 0, 0));
	}

	void key(WPEEventType type, guint keyval, WPEModifiers m) {
		guint keycode = 0, n = 0;
		WPEKeymapEntry *entries = nullptr;
		WPEKeymap *keymap = wpe_display_get_keymap(wpe_view_get_display(view_));
		if (wpe_keymap_get_entries_for_keyval(keymap, keyval, &entries, &n) && n) keycode = entries[0].keycode;
		g_free(entries);
		send(wpe_event_keyboard_new(type, view_, WPE_INPUT_SOURCE_KEYBOARD, now(), m, keycode, keyval));
	}

	int keyboard() {
		if (host_.reserved_key()) return 0;  // a shortcut of the window
		if (Fl::event_state(FL_CTRL) && Fl::event_key() == 'v') Fl::paste(*this, 1);
		int removed = 0;
		const bool composed = Fl::compose(removed);
		// a dead key shows its accent and takes it back when the letter arrives
		for (int i = 0; i < removed; i++) {
			key(WPE_EVENT_KEYBOARD_KEY_DOWN, 0xff08, WPEModifiers(0));  // BackSpace
			key(WPE_EVENT_KEYBOARD_KEY_UP, 0xff08, WPEModifiers(0));
		}
		const int k = Fl::event_key();
		const char *typed = Fl::event_text();
		const bool shortcut = Fl::event_state(FL_CTRL | FL_ALT | FL_META) != 0 && !composed;
		if (composed && Fl::event_length() > 0 && !Fl::event_state(FL_CTRL) &&
		    static_cast<unsigned char>(typed[0]) >= 0x20 && typed[0] != 0x7f) {
			// what was typed, one character at a time
			for (const char *p = typed, *end = typed + Fl::event_length(); p < end; p = g_utf8_next_char(p)) {
				const guint value = wpe_unicode_to_keyval(g_utf8_get_char(p));
				key(WPE_EVENT_KEYBOARD_KEY_DOWN, value, modifiers());
				if (p + 4 < end) key(WPE_EVENT_KEYBOARD_KEY_UP, value, modifiers());
				else held_[k] = value;
			}
			return 1;
		}
		// special keys (FLTK uses the same numbers as xkb) and shortcuts
		const bool special = k >= 0xfd00;
		if (!special && !shortcut && Fl::event_length() == 0) return 1;  // a dead key, or Shift alone
		const guint value = special ? guint(k) : wpe_unicode_to_keyval(guint32(k));
		held_[k] = value;
		key(WPE_EVENT_KEYBOARD_KEY_DOWN, value, modifiers());
		return 1;
	}

	// ---- signals of WebKit ----

	// keeps a GObject alive until the user answers
	static std::shared_ptr<void> hold(gpointer object) { return {g_object_ref(object), g_object_unref}; }

	void connect_signals() {
		auto changed = +[](WpePage *p) { p->host_.changed(*p); };
		for (const char *s : {"notify::uri", "notify::estimated-load-progress", "notify::is-loading"})
			g_signal_connect_swapped(web_, s, G_CALLBACK(changed), this);
		g_signal_connect_swapped(web_, "notify::title", G_CALLBACK(+[](WpePage *p) {
			p->host_.changed(*p);
			if (!p->loading()) p->host_.visited(*p);
		}), this);
		g_signal_connect(web_, "load-changed", G_CALLBACK(+[](WebKitWebView *, WebKitLoadEvent e, WpePage *p) {
			if (e == WEBKIT_LOAD_STARTED) p->sought_.clear();
			if (e == WEBKIT_LOAD_FINISHED) p->host_.visited(*p);
			p->host_.changed(*p);
		}), this);
		g_signal_connect(web_, "mouse-target-changed",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitHitTestResult *hit, guint, WpePage *p) {
			p->host_.hover(*p, webkit_hit_test_result_context_is_link(hit)
			                       ? text(webkit_hit_test_result_get_link_uri(hit))
			                       : std::string());
		}), this);
		g_signal_connect(web_, "create",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitNavigationAction *, WpePage *p) -> WebKitWebView * {
			Page *tab = p->host_.open_tab(*p, true);
			return tab ? static_cast<WpePage *>(tab)->web_ : nullptr;
		}), this);
		g_signal_connect(web_, "close", G_CALLBACK(+[](WebKitWebView *, WpePage *p) { p->host_.close_tab(*p); }),
		                 this);
		g_signal_connect(web_, "script-dialog",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitScriptDialog *dialog, WpePage *p) -> gboolean {
			std::shared_ptr<WebKitScriptDialog> held(webkit_script_dialog_ref(dialog), [](WebKitScriptDialog *d) {
				webkit_script_dialog_close(d);
				webkit_script_dialog_unref(d);
			});
			const std::string message = text(webkit_script_dialog_get_message(dialog));
			switch (webkit_script_dialog_get_dialog_type(dialog)) {
			case WEBKIT_SCRIPT_DIALOG_ALERT:
				p->host_.alert(*p, message, [held] {});
				break;
			case WEBKIT_SCRIPT_DIALOG_CONFIRM:
			case WEBKIT_SCRIPT_DIALOG_BEFORE_UNLOAD_CONFIRM:
				p->host_.confirm(*p, message, [held](bool yes) {
					webkit_script_dialog_confirm_set_confirmed(held.get(), yes);
				});
				break;
			case WEBKIT_SCRIPT_DIALOG_PROMPT:
				p->host_.prompt(*p, message, text(webkit_script_dialog_prompt_get_default_text(dialog)),
				                [held](std::optional<std::string> answer) {
					if (answer) webkit_script_dialog_prompt_set_text(held.get(), answer->c_str());
				});
				break;
			}
			return TRUE;
		}), this);
		g_signal_connect(web_, "permission-request",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitPermissionRequest *request, WpePage *p) -> gboolean {
			Permission what = Permission::Other;
			if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(request)) what = Permission::Location;
			else if (WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(request)) what = Permission::Notifications;
			else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(request))
				what = webkit_user_media_permission_is_for_video_device(
				           WEBKIT_USER_MEDIA_PERMISSION_REQUEST(request))
				           ? Permission::Camera
				           : Permission::Microphone;
			auto held = hold(request);
			p->host_.permission(*p, what, [held](bool yes) {
				auto *r = WEBKIT_PERMISSION_REQUEST(held.get());
				if (yes) webkit_permission_request_allow(r);
				else webkit_permission_request_deny(r);
			});
			return TRUE;
		}), this);
		g_signal_connect(web_, "authenticate",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitAuthenticationRequest *request, WpePage *p) -> gboolean {
			std::string where = text(webkit_authentication_request_get_host(request));
			const std::string realm = text(webkit_authentication_request_get_realm(request));
			if (!realm.empty()) where += " (" + realm.substr(0, 80) + ")";
			auto held = hold(request);
			p->host_.credentials(*p, where, [held](std::optional<std::pair<std::string, std::string>> answer) {
				auto *r = WEBKIT_AUTHENTICATION_REQUEST(held.get());
				if (!answer) {
					webkit_authentication_request_cancel(r);
					return;
				}
				WebKitCredential *c = webkit_credential_new(answer->first.c_str(), answer->second.c_str(),
				                                            WEBKIT_CREDENTIAL_PERSISTENCE_FOR_SESSION);
				webkit_authentication_request_authenticate(r, c);
				webkit_credential_free(c);
			});
			return TRUE;
		}), this);
		g_signal_connect(web_, "run-file-chooser",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitFileChooserRequest *request, WpePage *p) -> gboolean {
			auto held = hold(request);
			p->host_.choose_files(*p, webkit_file_chooser_request_get_select_multiple(request),
			                      [held](std::vector<std::string> files) {
				auto *r = WEBKIT_FILE_CHOOSER_REQUEST(held.get());
				if (files.empty()) {
					webkit_file_chooser_request_cancel(r);
					return;
				}
				std::vector<const char *> list;
				for (const std::string &f : files) list.push_back(f.c_str());
				list.push_back(nullptr);
				webkit_file_chooser_request_select_files(r, list.data());
			});
			return TRUE;
		}), this);
		g_signal_connect(web_, "context-menu",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitContextMenu *menu, WebKitHitTestResult *, WpePage *p)
		                                  -> gboolean {
			p->context_menu(menu);
			return TRUE;
		}), this);
		g_signal_connect(web_, "show-option-menu",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitOptionMenu *menu, WebKitRectangle *where, WpePage *p)
		                                  -> gboolean {
			std::vector<Choice> entries;
			const guint n = std::min(webkit_option_menu_get_n_items(menu), 500u);
			for (guint i = 0; i < n; i++) {
				WebKitOptionMenuItem *item = webkit_option_menu_get_item(menu, i);
				Choice c;
				c.label = text(webkit_option_menu_item_get_label(item));
				c.enabled = webkit_option_menu_item_is_enabled(item) &&
				            !webkit_option_menu_item_is_group_label(item);
				c.chosen = webkit_option_menu_item_is_selected(item);
				c.id = int(i);
				entries.push_back(std::move(c));
			}
			auto held = hold(menu);
			p->host_.menu(*p, std::move(entries), p->x() + where->x, p->y() + where->y + where->height,
			              [held](std::optional<int> picked) {
				auto *m = WEBKIT_OPTION_MENU(held.get());
				if (picked) webkit_option_menu_activate_item(m, guint(*picked));
				else webkit_option_menu_close(m);
			});
			return TRUE;
		}), this);
		g_signal_connect(web_, "decide-policy",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitPolicyDecision *decision,
		                                WebKitPolicyDecisionType type, WpePage *p) -> gboolean {
			return p->policy(decision, type);
		}), this);
		g_signal_connect(web_, "web-process-terminated",
		                 G_CALLBACK(+[](WebKitWebView *, WebKitWebProcessTerminationReason, WpePage *p) {
			p->pixel_w_ = 0;
			p->load_html(std::string("<meta charset=utf-8><p>") + _("The page stopped working. Reload it."), "");
		}), this);
	}

	bool policy(WebKitPolicyDecision *decision, WebKitPolicyDecisionType type) {
		if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
			// what cannot be shown is downloaded
			if (webkit_response_policy_decision_is_mime_type_supported(WEBKIT_RESPONSE_POLICY_DECISION(decision)))
				return false;
			webkit_policy_decision_download(decision);
			return true;
		}
		WebKitNavigationAction *action = webkit_navigation_policy_decision_get_navigation_action(
		    WEBKIT_NAVIGATION_POLICY_DECISION(decision));
		const std::string target = text(webkit_uri_request_get_uri(webkit_navigation_action_get_request(action)));
		// middle click or Ctrl+click on a link: a tab behind this one
		const bool behind = webkit_navigation_action_get_navigation_type(action) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED &&
		                    (webkit_navigation_action_get_mouse_button(action) == WPE_BUTTON_MIDDLE ||
		                     (webkit_navigation_action_get_modifiers(action) & WPE_MODIFIER_KEYBOARD_CONTROL));
		if (!behind) return false;
		webkit_policy_decision_ignore(decision);
		if (target.rfind("http:", 0) == 0 || target.rfind("https:", 0) == 0)
			if (Page *tab = host_.open_tab(*this, false)) tab->load(target);
		return true;
	}

	void drop_menu_actions() {
		for (GAction *a : actions_) g_object_unref(a);
		actions_.clear();
	}

	void context_menu(WebKitContextMenu *menu) {
		drop_menu_actions();
		std::vector<Choice> entries;
		for (GList *l = webkit_context_menu_get_items(menu); l; l = l->next) {
			auto *item = WEBKIT_CONTEXT_MENU_ITEM(l->data);
			Choice c;
			if (webkit_context_menu_item_is_separator(item)) {
				c.separator = true;
				entries.push_back(c);
				continue;
			}
			GAction *action = webkit_context_menu_item_get_gaction(item);
			if (!action || webkit_context_menu_item_get_submenu(item)) continue;
			c.label = menu_label(item);
			c.enabled = g_action_get_enabled(action);
			c.id = int(actions_.size());
			actions_.push_back(G_ACTION(g_object_ref(action)));
			entries.push_back(std::move(c));
		}
		int mx = 0, my = 0;
		if (!webkit_context_menu_get_position(menu, &mx, &my)) {
			mx = last_x_;
			my = last_y_;
		}
		Fl::paste(*this, 1);  // so that "Paste" has the clipboard of now
		WebKitWebView *web = web_;
		std::shared_ptr<void> alive = hold(web);
		std::vector<GAction *> actions = actions_;
		std::vector<std::shared_ptr<void>> held;
		for (GAction *a : actions) held.push_back(hold(a));
		host_.menu(*this, std::move(entries), x() + mx, y() + my, [alive, held, actions](std::optional<int> id) {
			if (id && *id >= 0 && std::size_t(*id) < actions.size()) g_action_activate(actions[std::size_t(*id)], nullptr);
		});
	}

	Host &host_;
	WebKitWebView *web_ = nullptr;
	WPEView *view_ = nullptr;
	std::vector<std::uint8_t> pixels_;
	int pixel_w_ = 0, pixel_h_ = 0;
	double scale_ = 1;
	Fl_Cursor cursor_ = FL_CURSOR_DEFAULT;
	std::string sought_;
	std::vector<GAction *> actions_;
	std::map<int, guint> held_;  // keys down: FLTK key to keyval
	int last_x_ = 0, last_y_ = 0;
};

int WpePage::handle(int event) {
	switch (event) {
	case FL_ENTER:
		move_event(WPE_EVENT_POINTER_ENTER);
		if (window()) window()->cursor(cursor_);
		return 1;
	case FL_LEAVE:
		move_event(WPE_EVENT_POINTER_LEAVE);
		if (window()) window()->cursor(FL_CURSOR_DEFAULT);
		return 1;
	case FL_MOVE:
	case FL_DRAG: move_event(WPE_EVENT_POINTER_MOVE); return 1;
	case FL_PUSH:
		if (Fl::focus() != this) take_focus();
		last_x_ = Fl::event_x() - x();
		last_y_ = Fl::event_y() - y();
		button_event(WPE_EVENT_POINTER_DOWN);
		return 1;
	case FL_RELEASE: button_event(WPE_EVENT_POINTER_UP); return 1;
	case FL_MOUSEWHEEL:
		send(wpe_event_scroll_new(view_, WPE_INPUT_SOURCE_MOUSE, now(), modifiers(), -Fl::event_dx(),
		                          -Fl::event_dy(), FALSE, FALSE, Fl::event_x() - x(), Fl::event_y() - y()));
		return 1;
	case FL_FOCUS: wpe_view_focus_in(view_); return 1;
	case FL_UNFOCUS: wpe_view_focus_out(view_); return 1;
	case FL_KEYBOARD: return keyboard();
	case FL_KEYUP: {
		const auto down = held_.find(Fl::event_key());
		if (down == held_.end()) return 0;
		key(WPE_EVENT_KEYBOARD_KEY_UP, down->second, modifiers());
		held_.erase(down);
		return 1;
	}
	case FL_PASTE: set_web_clipboard(Fl::event_text(), Fl::event_length()); return 1;
	default: return Page::handle(event);
	}
}

gboolean view_render_buffer(WPEView *view, WPEBuffer *buffer, const WPERectangle *, guint, GError **) {
	if (WpePage *page = EDE_WEB_VIEW(view)->page) page->show_buffer(buffer);
	struct Done {
		WPEView *view;
		WPEBuffer *buffer;
	};
	auto *done = new Done{WPE_VIEW(g_object_ref(view)), WPE_BUFFER(g_object_ref(buffer))};
	// the pixels are copied: the buffer goes back at the pace of the screen
	g_timeout_add_full(G_PRIORITY_DEFAULT, 16, +[](gpointer data) -> gboolean {
		auto *d = static_cast<Done *>(data);
		wpe_view_buffer_rendered(d->view, d->buffer);
		wpe_view_buffer_released(d->view, d->buffer);
		return G_SOURCE_REMOVE;
	}, done, +[](gpointer data) {
		auto *d = static_cast<Done *>(data);
		g_object_unref(d->view);
		g_object_unref(d->buffer);
		delete d;
	});
	return TRUE;
}

void view_set_cursor(WPEView *view, const char *name) {
	if (WpePage *page = EDE_WEB_VIEW(view)->page) page->cursor(name);
}

void ede_web_view_class_init(EdeWebViewClass *klass) {
	WPEViewClass *view = WPE_VIEW_CLASS(klass);
	view->render_buffer = view_render_buffer;
	view->set_cursor_from_name = view_set_cursor;
}
void ede_web_view_init(EdeWebView *) {}

// a video asks for the whole screen
gboolean toplevel_set_fullscreen(WPEToplevel *toplevel, gboolean on) {
	wpe_toplevel_foreach_view(toplevel, +[](WPEToplevel *, WPEView *view, gpointer data) -> gboolean {
		if (EDE_IS_WEB_VIEW(view))
			if (WpePage *page = EDE_WEB_VIEW(view)->page) page->fullscreen(GPOINTER_TO_INT(data));
		return FALSE;
	}, GINT_TO_POINTER(on));
	int state = wpe_toplevel_get_state(toplevel) & ~WPE_TOPLEVEL_STATE_FULLSCREEN;
	if (on) state |= WPE_TOPLEVEL_STATE_FULLSCREEN;
	wpe_toplevel_state_changed(toplevel, WPEToplevelState(state));
	return TRUE;
}

void ede_web_toplevel_class_init(EdeWebToplevelClass *klass) {
	WPE_TOPLEVEL_CLASS(klass)->set_fullscreen = toplevel_set_fullscreen;
}
void ede_web_toplevel_init(EdeWebToplevel *) {}

gboolean display_connect(WPEDisplay *, GError **) { return TRUE; }
WPEView *display_create_view(WPEDisplay *display) {
	return WPE_VIEW(g_object_new(EDE_TYPE_WEB_VIEW, "display", display, nullptr));
}
WPEToplevel *display_create_toplevel(WPEDisplay *display, guint) {
	auto *t = WPE_TOPLEVEL(g_object_new(EDE_TYPE_WEB_TOPLEVEL, "display", display, nullptr));
	wpe_toplevel_state_changed(t, WPE_TOPLEVEL_STATE_ACTIVE);
	return t;
}
WPEClipboard *display_get_clipboard(WPEDisplay *display) {
	if (!clipboard) clipboard = WPE_CLIPBOARD(g_object_new(EDE_TYPE_WEB_CLIPBOARD, "display", display, nullptr));
	return WPE_CLIPBOARD(g_object_ref(clipboard));
}

void ede_web_display_class_init(EdeWebDisplayClass *klass) {
	WPEDisplayClass *display = WPE_DISPLAY_CLASS(klass);
	display->connect = display_connect;
	display->create_view = display_create_view;
	display->create_toplevel = display_create_toplevel;
	display->get_clipboard = display_get_clipboard;
}
void ede_web_display_init(EdeWebDisplay *) {}

// ---- downloads ----

struct Download {
	Host *host = nullptr;
	std::string path;
	bool failed = false;
};

void download_started(WebKitNetworkSession *, WebKitDownload *download, Host **host) {
	auto *d = new Download;
	d->host = *host;
	g_object_set_data_full(G_OBJECT(download), "ede-download", d,
	                       +[](gpointer p) { delete static_cast<Download *>(p); });
	g_signal_connect(download, "decide-destination",
	                 G_CALLBACK(+[](WebKitDownload *dl, const char *suggested, Download *state) -> gboolean {
		if (state->host) state->path = state->host->download_to(suggested ? suggested : "");
		if (state->path.empty())
			webkit_download_cancel(dl);
		else
			webkit_download_set_destination(dl, state->path.c_str());
		return TRUE;
	}), d);
	g_signal_connect(download, "notify::estimated-progress",
	                 G_CALLBACK(+[](WebKitDownload *dl, GParamSpec *, Download *state) {
		if (state->host && !state->path.empty())
			state->host->download_state(state->path, webkit_download_get_estimated_progress(dl), false, "");
	}), d);
	g_signal_connect(download, "failed", G_CALLBACK(+[](WebKitDownload *, GError *error, Download *state) {
		state->failed = true;
		if (state->host) state->host->download_state(state->path, 0, true, error ? error->message : "?");
	}), d);
	g_signal_connect(download, "finished", G_CALLBACK(+[](WebKitDownload *, Download *state) {
		if (state->host && !state->failed && !state->path.empty())
			state->host->download_state(state->path, 1, true, "");
	}), d);
}

// ---- the engine ----

class WpeEngine : public Engine {
public:
	WpeEngine(WPEDisplay *display, const EngineSettings &s) : display_(display) {
		session_ = webkit_network_session_new(s.data_dir.c_str(), s.cache_dir.c_str());
		WebKitCookieManager *cookies = webkit_network_session_get_cookie_manager(session_);
		const std::string file = s.data_dir + "/cookies.sqlite";
		webkit_cookie_manager_set_persistent_storage(cookies, file.c_str(), WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
		webkit_cookie_manager_set_accept_policy(cookies, WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
		g_signal_connect(session_, "download-started", G_CALLBACK(download_started), &host_);
		settings_ = webkit_settings_new();
		webkit_settings_set_enable_developer_extras(settings_, FALSE);
		webkit_settings_set_enable_smooth_scrolling(settings_, TRUE);
		Fl::add_check(pump);
		Fl::add_clipboard_notify(clipboard_changed, this);
	}

	~WpeEngine() override {
		Fl::remove_check(pump);
		Fl::remove_clipboard_notify(clipboard_changed);
		Fl::remove_timeout(wake_timer);
		for (const GPollFD &p : watched) Fl::remove_fd(p.fd);
		watched.clear();
		g_object_unref(settings_);
		g_object_unref(session_);
		g_clear_object(&clipboard);
		g_object_unref(display_);
	}

	Page *page(int x, int y, int w, int h, Host &host, Page *related) override {
		host_ = &host;
		WebKitWebView *from = related ? static_cast<WpePage *>(related)->web() : nullptr;
		return new WpePage(x, y, w, h, host, display_, session_, settings_, from);
	}

	void clear_site_data() override {
		webkit_website_data_manager_clear(webkit_network_session_get_website_data_manager(session_),
		                                  WEBKIT_WEBSITE_DATA_ALL, 0, nullptr, nullptr, nullptr);
	}

	std::string name() const override {
		return "WPE WebKit " + std::to_string(webkit_get_major_version()) + "." +
		       std::to_string(webkit_get_minor_version()) + "." + std::to_string(webkit_get_micro_version());
	}

private:
	// another program copied: bring it, so a page can paste it
	static void clipboard_changed(int source, void *) {
		if (source != 1) return;
		Fl_Widget *focus = Fl::focus();
		if (auto *page = dynamic_cast<WpePage *>(focus)) Fl::paste(*page, 1);
	}

	WPEDisplay *display_;
	WebKitNetworkSession *session_ = nullptr;
	WebKitSettings *settings_ = nullptr;
	Host *host_ = nullptr;
};

}  // namespace

std::unique_ptr<Engine> start_engine(const EngineSettings &settings, std::string &error) {
	WPEDisplay *display = WPE_DISPLAY(g_object_new(EDE_TYPE_WEB_DISPLAY, nullptr));
	GError *problem = nullptr;
	if (!wpe_display_connect(display, &problem)) {
		error = problem ? problem->message : "";
		g_clear_error(&problem);
		g_object_unref(display);
		return nullptr;
	}
	g_main_context_acquire(g_main_context_default());
	return std::make_unique<WpeEngine>(display, settings);
}

}  // namespace web
