#pragma once

#include "error.hpp"

extern std::wstring get_error_dlg_title();

#define FAR_ERROR_HANDLER_BEGIN \
	try \
	{ \
		try \
		{

#define FAR_ERROR_HANDLER_END(return_error, return_cancel, silent) \
		} \
		catch (const Error& e) \
		{ \
			if (e.code == E_ABORT) \
			{ \
				return_cancel; \
			} \
			else \
			{ \
				if (!(silent)) \
					Far::error_dlg(get_error_dlg_title(), e); \
				return_error; \
			} \
		} \
		catch (const std::exception& e) \
		{ \
			if (!(silent)) \
				Far::error_dlg(get_error_dlg_title(), e); \
			return_error; \
		} \
	} \
	catch (...) \
	{ \
		return_error; \
	}

namespace Far
{
	extern FarStandardFunctions g_fsf;

	void init(const PluginStartupInfo* psi);
	std::wstring get_plugin_module_path();

	const wchar_t* msg_ptr(int id);
	std::wstring get_msg(int id);

	unsigned get_optimal_msg_width();
	intptr_t message(const GUID& id, const std::wstring& msg, int button_cnt = 0, FARMESSAGEFLAGS flags = 0);

	class MenuItems: public std::vector<std::wstring>
	{
	public:
		unsigned add(std::wstring_view item);
	};

	intptr_t menu(const GUID& id, const std::wstring& title, const MenuItems& items, const wchar_t* help = {});

	std::wstring get_progress_bar_str(unsigned width, uint64_t completed, uint64_t total);
	void set_progress_state(TBPFLAG state);
	void set_progress_value(uint64_t completed, uint64_t total);
	void progress_notify();

	void call_user_apc(void* param);
	bool post_macro(const std::wstring& macro);
	void quit();

	HANDLE save_screen();
	void restore_screen(HANDLE h_scr);
	void flush_screen();

	intptr_t viewer(const std::wstring& file_name, const std::wstring& title, VIEWER_FLAGS flags = 0);
	intptr_t editor(const std::wstring& file_name, const std::wstring& title, EDITOR_FLAGS flags = 0);

	void update_panel(HANDLE h_panel, bool keep_selection, bool reset_pos = false);
	void set_view_mode(HANDLE h_panel, unsigned view_mode);
	void set_sort_mode(HANDLE h_panel, unsigned sort_mode);
	void set_reverse_sort(HANDLE h_panel, bool reverse_sort);
	void set_directories_first(HANDLE h_panel, bool first);

	bool get_panel_info(HANDLE h_panel, PanelInfo& panel_info);
	bool is_real_file_panel(const PanelInfo& panel_info);
	std::wstring get_panel_dir(HANDLE h_panel);

	void get_panel_item(HANDLE h_panel, FILE_CONTROL_COMMANDS command, size_t index, Buffer<unsigned char>& buf);

	struct PanelItem
	{
		uintptr_t file_attributes;
		FILETIME creation_time;
		FILETIME last_access_time;
		FILETIME last_write_time;
		uint64_t file_size;
		uint64_t pack_size;
		std::wstring file_name;
		std::wstring alt_file_name;
		void* user_data;
	};

	PanelItem get_current_panel_item(HANDLE h_panel);
	PanelItem get_panel_item(HANDLE h_panel, size_t index);
	PanelItem get_selected_panel_item(HANDLE h_panel, size_t index);

	void error_dlg(std::wstring_view title, const Error& e);
	void info_dlg(const GUID& id, std::wstring_view title, std::wstring_view msg);
	bool input_dlg(const GUID& id, const std::wstring& title, const std::wstring& msg, std::wstring& text, INPUTBOXFLAGS flags = 0);

#define AUTO_SIZE static_cast<intptr_t>(-1)
	const unsigned c_x_frame = 5;
	const unsigned c_y_frame = 2;

	struct DialogItem
	{
		FARDIALOGITEMTYPES type{};
		size_t x1{};
		size_t y1{};
		size_t x2{};
		size_t y2{};
		FARDIALOGITEMFLAGS flags{};
		int selected{};
		size_t history_idx{};
		size_t mask_idx{};
		size_t text_idx{};
		size_t list_idx{};
		size_t list_size{};
		size_t list_pos{};
	};

	class Dialog
	{
	public:
		Dialog(std::wstring_view title, const GUID* guid, unsigned width = 60, const wchar_t* help = {}, FARDIALOGFLAGS flags = 0);
		virtual ~Dialog() = default;
		// create different controls
		void new_line();
		void reset_line();
		void spacer(size_t size);
		void pad(size_t pos);
		size_t separator();
		size_t separator(std::wstring_view text);
		size_t label(std::wstring_view text, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		size_t edit_box(std::wstring_view text, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		size_t mask_edit_box(std::wstring_view text, std::wstring_view mask, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		size_t history_edit_box(std::wstring_view text, std::wstring_view history_name, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		size_t fix_edit_box(std::wstring_view text, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		size_t pwd_edit_box(std::wstring_view text, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		size_t button(std::wstring_view text, FARDIALOGITEMFLAGS flags = 0);

		size_t def_button(std::wstring_view text, FARDIALOGITEMFLAGS flags = 0)
		{
			return button(text, flags | DIF_DEFAULTBUTTON);
		}

		size_t check_box(std::wstring_view text, int value, FARDIALOGITEMFLAGS flags = 0);

		size_t check_box(std::wstring_view text, bool value, FARDIALOGITEMFLAGS flags = 0)
		{
			return check_box(text, value? BSTATE_CHECKED : BSTATE_UNCHECKED, flags);
		}

		size_t check_box3(std::wstring_view text, bool value, bool value_defined, FARDIALOGITEMFLAGS flags = 0)
		{
			return check_box(text, value_defined? (value? BSTATE_CHECKED : BSTATE_UNCHECKED) : BSTATE_3STATE, flags | DIF_3STATE);
		}

		size_t check_box3(std::wstring_view text, TriState value, FARDIALOGITEMFLAGS flags = 0)
		{
			return check_box(text, value == triUndef? BSTATE_3STATE : value == triTrue? BSTATE_CHECKED : BSTATE_UNCHECKED, flags | DIF_3STATE);
		}

		size_t radio_button(std::wstring_view text, bool value, FARDIALOGITEMFLAGS flags = 0);
		size_t combo_box(const std::vector<std::wstring>& list_items, size_t sel_idx, size_t boxsize = AUTO_SIZE, FARDIALOGITEMFLAGS flags = 0);
		// utilities to set/get control values
		std::wstring get_text(size_t ctrl_id) const;
		void set_text(size_t ctrl_id, const std::wstring& text) const;
		bool get_check(size_t ctrl_id) const;
		void set_check(size_t ctrl_id, bool check = true) const;
		TriState get_check3(size_t ctrl_id) const;
		void set_check3(size_t ctrl_id, TriState check) const;
		size_t get_list_pos(size_t ctrl_id) const;
		void set_list_pos(size_t ctrl_id, uintptr_t pos) const;
		void set_focus(size_t ctrl_id) const;
		void enable(size_t ctrl_id, bool enable) const;
		void set_visible(size_t ctrl_id, bool visible) const;

	protected:
		class DisableEvents
		{
		public:
			explicit DisableEvents(Dialog& dlg):
				dlg(dlg),
				events_enabled(dlg.events_enabled)
			{
				dlg.events_enabled = false;
				dlg.send_message(DM_ENABLEREDRAW, FALSE);
			}
			~DisableEvents()
			{
				dlg.send_message(DM_ENABLEREDRAW, TRUE);
				dlg.events_enabled = events_enabled;
			}

		private:
			Dialog& dlg;
			bool events_enabled;
		};

		size_t get_label_len(std::wstring_view str, FARDIALOGITEMFLAGS flags);
		intptr_t default_dialog_proc(intptr_t msg, intptr_t param1, void* param2) const;
		virtual intptr_t dialog_proc(intptr_t msg, intptr_t param1, void* param2)
		{
			return default_dialog_proc(msg, param1, param2);
		}
		void set_width(unsigned width)
		{
			client_xs = width;
		}
		intptr_t send_message(intptr_t msg, intptr_t param1, void* param2 = {}) const;

		// display dialog
		intptr_t show();

	private:
		static intptr_t WINAPI internal_dialog_proc(HANDLE h_dlg, intptr_t msg, intptr_t param1, void* param2);

		size_t new_value(std::wstring_view text);
		const std::wstring& get_value(size_t idx) const;
		void frame(std::wstring_view text);
		void calc_frame_size();
		size_t new_item(const DialogItem& di);

		size_t client_xs;
		size_t client_ys{};
		size_t x;
		size_t y;
		const wchar_t* help;
		FARDIALOGFLAGS m_flags;
		std::vector<std::wstring> values;
		std::vector<DialogItem> items;
		HANDLE h_dlg{};
		const GUID* guid;
		bool events_enabled{true};
	};

	class Regex: NonCopyable
	{
	public:
		Regex();
		~Regex();
		size_t search(const std::wstring& expr, const std::wstring& text) const;

	private:
		HANDLE h_regex;
	};

	class Selection
	{
	public:
		explicit Selection(HANDLE h_plugin);
		~Selection();
		void select(unsigned idx, bool value) const;

	private:
		HANDLE h_plugin;
	};

	class FileFilter: NonCopyable
	{
	public:
		FileFilter();
		~FileFilter();
		bool create(HANDLE h_panel, int type);
		bool menu() const;
		void start() const;
		bool match(const PluginPanelItem& panel_item) const;

	private:
		void clean();

		HANDLE h_filter;
	};

	std::wstring get_absolute_path(const std::wstring& rel_path);
	INT_PTR control(HANDLE h_panel, FILE_CONTROL_COMMANDS command, int param1 = 0, void* param2 = {});
	INT_PTR adv_control(ADVANCED_CONTROL_COMMANDS command, int param1 = 0, void* param2 = {});
	bool match_masks(const std::wstring& file_name, const std::wstring& masks);
	bool get_color(PaletteColors color_id, FarColor& color);
	bool panel_go_to_dir(HANDLE h_panel, const std::wstring& dir);
	bool panel_go_to_file(HANDLE h_panel, std::wstring_view file_path);
	void panel_go_to_part(HANDLE h_panel, int pidx);
	DWORD get_lang_id();
	void close_panel(HANDLE h_panel, const std::wstring& dir);
	void open_help(const std::wstring& topic);

	class Settings
	{
	public:
		Settings();
		~Settings();

		bool create(bool app_settings = false);
		bool set_dir(std::wstring_view path);
		bool list_dir(std::vector<std::wstring>& result) const;
		bool set(const wchar_t* name, uint64_t value) const;
		bool set(const wchar_t* name, const std::wstring& value) const;
		bool set(const wchar_t* name, const void* value, size_t value_size) const;
		bool get(const wchar_t* name, uint64_t& value) const;
		bool get(const wchar_t* name, std::wstring& value) const;
		bool get(const wchar_t* name, ByteVector& value) const;
		bool get(size_t root, const wchar_t* name, uint64_t& value) const;
		bool get(size_t root, const wchar_t* name, std::wstring& value) const;
		bool get(size_t root, const wchar_t* name, ByteVector& value) const;
		bool del(const wchar_t* name) const;
		bool del_dir(const wchar_t* name) const;

	private:
		INT_PTR control(FAR_SETTINGS_CONTROL_COMMANDS command, void* param = {}) const;
		void clean();

		HANDLE handle;
		size_t dir_id;
	};

	const ArclitePrivateInfo* get_system_functions();
}
