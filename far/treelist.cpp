/*
treelist.cpp

Tree panel
*/
/*
Copyright © 1996 Eugene Roshal
Copyright © 2000 Far Group
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.
3. The name of the authors may not be used to endorse or promote products
   derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

// BUGBUG
#include "platform.headers.hpp"

// Self:
#include "treelist.hpp"

// Internal:
#include "keyboard.hpp"
#include "farcolor.hpp"
#include "keys.hpp"
#include "filepanels.hpp"
#include "filelist.hpp"
#include "cmdline.hpp"
#include "scantree.hpp"
#include "copy.hpp"
#include "qview.hpp"
#include "ctrlobj.hpp"
#include "help.hpp"
#include "lockscrn.hpp"
#include "macroopcode.hpp"
#include "refreshwindowmanager.hpp"
#include "taskbar.hpp"
#include "interf.hpp"
#include "message.hpp"
#include "clipboard.hpp"
#include "config.hpp"
#include "delete.hpp"
#include "mkdir.hpp"
#include "setattr.hpp"
#include "execute.hpp"
#include "dirmix.hpp"
#include "pathmix.hpp"
#include "processname.hpp"
#include "filestr.hpp"
#include "wakeful.hpp"
#include "colormix.hpp"
#include "plugins.hpp"
#include "manager.hpp"
#include "mix.hpp"
#include "lang.hpp"
#include "keybar.hpp"
#include "strmix.hpp"
#include "string_sort.hpp"
#include "cvtname.hpp"
#include "global.hpp"
#include "dialog.hpp"
#include "stddlg.hpp"
#include "datetime.hpp"

// Platform:
#include "platform.hpp"
#include "platform.fs.hpp"

// Common:
#include "common/function_ref.hpp"
#include "common/scope_exit.hpp"
#include "common/view/enumerate.hpp"

// External:
#include "format.hpp"
#include "log.hpp"

//----------------------------------------------------------------------------

static std::chrono::steady_clock::time_point TreeStartTime;
static int LastScrX = -1;
static int LastScrY = -1;

[[nodiscard]]
static string_view trim_separators(string_view Name)
{
	while (Name.size() > 1 && Name.back() == path::separator)
		Name.remove_suffix(1);
	return Name;
}

static string make_cache_tree_name(string_view const Folder, string_view Root, string_view const Volume, DWORD const Serial)
{
	switch (size_t RootSize;  ParsePath(Root, &RootSize))
	{
	case root_type::drive_letter:
		Root = Root.substr(0, 1);
		break;

	case root_type::win32nt_drive_letter:
		Root = Root.substr(4, 1);
		break;

	case root_type::remote:
		Root = Root.substr(2, RootSize - 2 - 1);
		break;

	case root_type::unc_remote:
		Root = Root.substr(8, RootSize - 8 - 1);
		break;

	case root_type::volume:
	case root_type::unknown_rootlike:
		Root = Root.substr(4, RootSize - 4 - 1);
		break;

	default:
		break;
	}

	Root = trim_separators(Root);

	string CompatibleRoot;
	CompatibleRoot.reserve(Root.size());
	std::ranges::replace_copy(Root, std::back_inserter(CompatibleRoot), path::separator, L'_');

	string EscapedVolume;
	for (const auto Char: Volume)
	{
		if (Char != L'%' && os::fs::is_valid_path_char(Char))
			EscapedVolume += Char;
		else
			EscapedVolume += far::format(L"%{:04X}"sv, static_cast<unsigned>(Char));
	}

	return path::join(Folder, far::format(L"{}.{}.{:08X}.tree"sv, CompatibleRoot, EscapedVolume, Serial));
}

static bool GetCacheTreeName(string_view const Root, string& strName, bool const CreateDir)
{
	string strVolumeName;
	DWORD dwVolumeSerialNumber;

	if (!os::fs::GetVolumeInformation(
		Root,
		&strVolumeName,
		&dwVolumeSerialNumber,
		nullptr,
		nullptr,
		nullptr
	))
		return false;

	const auto strFolderName = path::join(Global->Opt->LocalProfilePath, L"tree.cache"sv);

	if (CreateDir)
	{
		if (!os::fs::is_directory(strFolderName) && !os::fs::create_directory(strFolderName) && !os::fs::is_directory(strFolderName))
		{
			LOGWARNING(L"create_directory({}): {}"sv, strFolderName, os::last_error());
			return false;
		}

		// BUGBUG check result
		if (!os::fs::set_file_attributes(strFolderName, Global->Opt->Tree.TreeFileAttr))
		{
			LOGWARNING(L"set_file_attributes({}): {}"sv, strFolderName, os::last_error());
		}
	}

	strName = make_cache_tree_name(strFolderName, Root, strVolumeName, dwVolumeSerialNumber);
	return true;
}

static constexpr struct tree_path_less_t
{
	bool operator()(string_view Left, string_view Right) const
	{
		for (;;)
		{
			const auto LeftEnd = Left.find(path::separator);
			const auto RightEnd = Right.find(path::separator);
			const auto LeftPart = Left.substr(0, LeftEnd);
			const auto RightPart = Right.substr(0, RightEnd);

			if (LeftPart != RightPart)
			{
				if (const auto Result = string_sort::ordinal::compare_icase(LeftPart, RightPart); !std::is_eq(Result))
					return std::is_lt(Result);
			}

			if (LeftEnd == string::npos || RightEnd == string::npos)
				return LeftEnd == string::npos && RightEnd != string::npos;

			Left.remove_prefix(LeftEnd + 1);
			Right.remove_prefix(RightEnd + 1);
		}
	}
}
tree_path_less;

class TreeListCache
{
public:
	NONCOPYABLE(TreeListCache);
	MOVABLE(TreeListCache);

	TreeListCache() = default;

	void clear()
	{
		m_Names.clear();
		m_TreeName.clear();
	}

	bool empty() const { return m_Names.empty(); }

	void add(string_view Name)
	{
		Name = trim_separators(Name);

		m_Names.emplace(L"\\"sv);

		for (auto Pos = Name.find(path::separator, 1); Pos != string::npos; Pos = Name.find(path::separator, Pos + 1))
			m_Names.emplace(Name.substr(0, Pos));

		m_Names.emplace(Name);
	}

	void remove(string_view Name)
	{
		Name = trim_separators(Name);

		std::erase_if(m_Names, [&](string_view const i)
		{
			return is_in_subtree(i, Name);
		});
	}

	void rename(string_view OldName, string_view NewName)
	{
		OldName = trim_separators(OldName);
		NewName = trim_separators(NewName);

		std::vector<string> Renamed;
		for (const auto& Name: m_Names)
		{
			if (!is_in_subtree(Name, OldName) || Name.size() == OldName.size())
				continue;

			Renamed.emplace_back(concat(NewName, string_view(Name).substr(OldName.size())));
		}

		remove(OldName);
		add(NewName);

		for (const auto& Name: Renamed)
			add(Name);
	}

	const string& GetTreeName() const { return m_TreeName; }

	void SetTreeName(string_view const Name) { m_TreeName = Name; }

private:
	using cache_set = std::set<string, tree_path_less_t>;

	static bool is_in_subtree(string_view const Name, string_view const Root)
	{
		return starts_with_icase(Name, Root) && (Root == L"\\"sv || Name.size() == Root.size() || (Name.size() > Root.size() && Name[Root.size()] == path::separator));
	}

public:
	using const_iterator = cache_set::const_iterator;
	const_iterator begin() const { return m_Names.cbegin(); }
	const_iterator end() const { return m_Names.cend(); }

private:
	cache_set m_Names;
	string m_TreeName;
};

static TreeListCache& TreeCache()
{
	static TreeListCache cache;
	return cache;
}

static TreeListCache& tempTreeCache()
{
	static TreeListCache cache;
	return cache;
}

enum TREELIST_FLAGS
{
	FTREELIST_TREEISPREPARED = 16_bit,
	FTREELIST_UPDATEREQUIRED = 17_bit,
};

struct TreeItem
{
	string strName;
	size_t Depth{};
	size_t Parent{ string::npos };
	bool Last{ true };

	auto operator<=>(TreeItem const&) const = default;
	explicit(false) operator string_view() const { return strName; }
};

tree_panel_ptr TreeList::create(window_ptr Owner, int ModalMode)
{
	return std::make_shared<TreeList>(private_tag(), Owner, ModalMode);
}

TreeList::TreeList(private_tag, window_ptr Owner, int ModalMode):
	Panel(std::move(Owner))
{
	m_Type = panel_type::TREE_PANEL;
	m_CurFile=m_CurTopFile=0;
	m_Flags.Set(FTREELIST_UPDATEREQUIRED);
	m_Flags.Clear(FTREELIST_TREEISPREPARED);
	m_ModalMode = ModalMode;
}

TreeList::~TreeList()
{
	tempTreeCache().clear();
	FlushCache();
}

void TreeList::SetRootDir(string_view const NewRootDir)
{
	m_Root = NewRootDir;
	m_CurDir = NewRootDir;
}

void TreeList::DisplayObject()
{
	if (m_ReadingTree)
		return;

	if (m_Flags.Check(FSCROBJ_ISREDRAWING))
		return;

	m_Flags.Set(FSCROBJ_ISREDRAWING);

	if (m_Flags.Check(FTREELIST_UPDATEREQUIRED))
		Update(0);

	if (m_ExitCode)
		DisplayTree(false);

	m_Flags.Clear(FSCROBJ_ISREDRAWING);
}

string TreeList::GetTitle() const
{
	return msg(m_ModalMode? lng::MFindFolderTitle : lng::MTreeTitle);
}

enum tree_symbols
{
	parent,
	dir,
	last,

	count
};

static string tree_prefix(std::span<TreeItem> const ListData, size_t Index, size_t PrefixCount, string_view const (&TreeLineSymbol)[tree_symbols::count])
{
	const auto& Current = ListData[Index];
	string Result;
	for (size_t i = 0; i != PrefixCount; ++i)
		Result += TreeLineSymbol[tree_symbols::parent];

	for (auto Parent = Current.Parent; Parent != string::npos; Parent = ListData[Parent].Parent)
	{
		const auto& Item = ListData[Parent];
		if (Item.Last && Item.Depth && Item.Depth <= PrefixCount)
			Result[(Item.Depth - 1) * 2] = L' ';
	}

	Result += TreeLineSymbol[Current.Last? tree_symbols::last : tree_symbols::dir];
	return Result;
}

void TreeList::DisplayTree(bool Fast)
{
	const wchar_t TreeLineSymbolData[][2]
	{
		{ BoxSymbols[BS_V1],      L' ',             },
		{ BoxSymbols[BS_L_H1V1],  BoxSymbols[BS_H1] },
		{ BoxSymbols[BS_LB_H1V1], BoxSymbols[BS_H1] },
	};

	static_assert(std::size(TreeLineSymbolData) == tree_symbols::count);

	string_view const TreeLineSymbol[]
	{
		{ TreeLineSymbolData[0], std::size(TreeLineSymbolData[0]) },
		{ TreeLineSymbolData[1], std::size(TreeLineSymbolData[1]) },
		{ TreeLineSymbolData[2], std::size(TreeLineSymbolData[2]) },
	};

	static_assert(std::size(TreeLineSymbol) == tree_symbols::count);

	std::optional<LockScreen> LckScreen;

	if (!m_ModalMode && Parent()->GetAnotherPanel(this)->GetType() == panel_type::QVIEW_PANEL)
		LckScreen.emplace();

	CorrectPosition();

	if (!m_ListData.empty())
		m_CurDir = m_ListData[m_CurFile].strName; //BUGBUG

//    xstrncpy(CurDir,ListData[CurFile].Name,sizeof(CurDir));
	if (!Fast)
	{
		Box(m_Where, colors::PaletteColorToFarColor(COL_PANELBOX), DOUBLE_BOX);
		DrawSeparator(m_Where.bottom - 2 - (m_ModalMode != 0));

		const auto& strTitle = GetTitleForDisplay();
		if (!strTitle.empty())
		{
			SetColor((IsFocused() || m_ModalMode) ? COL_PANELSELECTEDTITLE:COL_PANELTITLE);
			GotoXY(m_Where.left + (m_Where.width() - static_cast<int>(strTitle.size())) / 2, m_Where.top);
			Text(strTitle);
		}
	}

	for (size_t I = m_Where.top + 1, J = m_CurTopFile; I < static_cast<size_t>(m_Where.bottom - 2 - (m_ModalMode != 0)); ++I, ++J)
	{
		GotoXY(m_Where.left + 1, static_cast<int>(I));
		SetColor(COL_PANELTEXT);
		Text(L' ');

		if (J < m_ListData.size() && m_Flags.Check(FTREELIST_TREEISPREPARED))
		{
			auto& CurPtr=m_ListData[J];

			if (!J)
			{
				DisplayTreeName(L"\\"sv, J);
			}
			else if (CurPtr.Depth)
			{
				size_t PrefixCount = 0;
				while (PrefixCount < CurPtr.Depth - 1 && WhereX() + 3 * PrefixCount < m_Where.right - 6u)
					++PrefixCount;

				Text(tree_prefix(m_ListData, J, PrefixCount, TreeLineSymbol));

				const auto pos = FindLastSlash(CurPtr.strName);
				if (pos != string::npos)
				{
					DisplayTreeName(string_view(CurPtr.strName).substr(pos + 1), J);
				}
			}
		}

		SetColor(COL_PANELTEXT);

		if (WhereX() < m_Where.right)
		{
			Text(string(m_Where.right - WhereX(), L' '));
		}
	}

	if (Global->Opt->ShowPanelScrollbar)
	{
		SetColor(COL_PANELSCROLLBAR);
		ScrollBar(m_Where.right, m_Where.top + 1, m_Where.height() - 4, m_CurTopFile, m_ListData.size());
	}

	SetColor(COL_PANELTEXT);
	SetScreen({ m_Where.left + 1, m_Where.bottom - (m_ModalMode? 2 : 1), m_Where.right - 1, m_Where.bottom - 1 }, L' ', colors::PaletteColorToFarColor(COL_PANELTEXT));

	if (!m_ListData.empty())
	{
		GotoXY(m_Where.left + 1, m_Where.bottom - 1);
		Text(pad_right(m_ListData[m_CurFile].strName, m_Where.width() - 2), m_Where.width() - 2);
	}

	UpdateViewPanel();
	RefreshTitle(); // не забудем прорисовать заголовок

	if (const auto ParentWindow = Parent())
		ParentWindow->ShowChildren();
}

void TreeList::DisplayTreeName(const string_view Name, const size_t Pos) const
{
	if (WhereX() > m_Where.right - 4)
		GotoXY(m_Where.right - 4, WhereY());

	if (Pos==static_cast<size_t>(m_CurFile))
	{
		GotoXY(WhereX()-1,WhereY());

		if (IsFocused() || m_ModalMode)
		{
			SetColor(Pos == m_WorkDir? COL_PANELSELECTEDCURSOR : COL_PANELCURSOR);
			Text(concat(L' ', cut_right(Name, m_Where.right - WhereX() - 3), L' '));
		}
		else
		{
			SetColor(Pos == m_WorkDir? COL_PANELSELECTEDTEXT : COL_PANELTEXT);
			Text(concat(L'[', cut_right(Name, m_Where.right - WhereX() - 3), L']'));
		}
	}
	else
	{
		SetColor(Pos == m_WorkDir? COL_PANELSELECTEDTEXT : COL_PANELTEXT);
		Text(cut_right(Name, m_Where.right - WhereX() - 1));
	}
}

void TreeList::Update(int Mode)
{
	if (!m_EnableUpdate)
		return;

	if (!IsVisible())
	{
		m_Flags.Set(FTREELIST_UPDATEREQUIRED);
		return;
	}

	m_Flags.Clear(FTREELIST_UPDATEREQUIRED);
	GetRoot();
	const auto LastTreeCount = m_ListData.size();
	int RetFromReadTree=TRUE;
	m_Flags.Clear(FTREELIST_TREEISPREPARED);
	const auto TreeFilePresent = ReadTreeFile();

	if (!TreeFilePresent)
		RetFromReadTree=ReadTree();

	m_Flags.Set(FTREELIST_TREEISPREPARED);

	if (!RetFromReadTree && m_ModalMode)
	{
		m_ExitCode=0;
		return;
	}

	if (RetFromReadTree && !m_ListData.empty() && (!(Mode & UPDATE_KEEP_SELECTION) || LastTreeCount != m_ListData.size()))
	{
		SyncDir();
		const auto& CurPtr = m_ListData[m_CurFile];

		if (!os::fs::exists(CurPtr.strName))
		{
			DelTreeName(CurPtr.strName);
			Update(UPDATE_KEEP_SELECTION);
			Show();
		}
	}
	else if (!RetFromReadTree)
	{
		Show();

		if (!m_ModalMode)
		{
			const auto AnotherPanel = Parent()->GetAnotherPanel(this);
			AnotherPanel->Update(UPDATE_KEEP_SELECTION|UPDATE_SECONDARY);
			AnotherPanel->Redraw();
		}
	}
}

class tree_progress: progress_impl
{
	enum
	{
		DlgW = 76,
		DlgH = 6,
	};

	enum items
	{
		pr_doublebox,
		pr_message,
		pr_dirs,

		pr_count
	};

public:
	tree_progress()
	{
		auto ProgressDlgItems = MakeDialogItems<items::pr_count>(
		{
			{ DI_DOUBLEBOX, {{ 3, 1 }, { DlgW - 4, DlgH - 2 }}, DIF_NONE,      msg(lng::MTreeTitle), },
			{ DI_TEXT,      {{ 5, 2 }, { DlgW - 6,        2 }}, DIF_NONE,      msg(lng::MReadingTree) },
			{ DI_TEXT,      {{ 5, 3 }, { DlgW - 6,        3 }}, DIF_SHOWAMPERSAND, {} },
		});

		init(ProgressDlgItems, { -1, -1, DlgW, DlgH });
	}

	void update(size_t const Count) const
	{
		set_dialog_item_text(m_Dialog.get(), items::pr_dirs, str(Count));
	}
};

static auto OpenTreeFile(string_view const Name, bool const Writable)
{
	return os::fs::file(Name, Writable? FILE_WRITE_DATA : FILE_READ_DATA, os::fs::file_share_read, nullptr, Writable? OPEN_ALWAYS : OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
}

static void read_tree_lines(std::istream& Stream, function_ref<void(string_view)> const Inserter)
{
	auto First = true;
	string Path;
	std::vector<size_t> Ends;

	for (const auto& i: enum_lines(Stream, CP_UTF16LE))
	{
		if (First)
		{
			First = false;
			if (i.Str != L"0 \\"sv)
				throw far_exception(L"Invalid tree file header"sv);

			Path = L"\\"sv;
			Ends.push_back(Path.size());
			Inserter(Path);
			continue;
		}

		const auto Space = i.Str.find(L' ');
		if (Space == string::npos || !Space || Space + 1 == i.Str.size())
			throw far_exception(L"Invalid tree file record"sv);

		size_t Depth = 0;
		for (const auto Char: i.Str.substr(0, Space))
		{
			if (Char < L'0' || Char > L'9' || Depth > (std::numeric_limits<size_t>::max() - (Char - L'0')) / 10)
				throw far_exception(L"Invalid tree file depth"sv);

			Depth = Depth * 10 + (Char - L'0');
		}

		const auto Name = i.Str.substr(Space + 1);
		if (!Depth || Depth > Ends.size() || Name.find_first_of(path::separators) != string::npos)
			throw far_exception(L"Invalid tree file record"sv);

		Path.resize(Ends[Depth - 1]);
		Ends.resize(Depth);

		if (Depth != 1)
			Path += path::separator;

		Path += Name;
		Ends.push_back(Path.size());
		Inserter(Path);
	}

	if (First)
		throw far_exception(L"Empty tree file"sv);
}

static void read_tree(const os::fs::file& TreeFile, function_ref<void(string_view)> const Inserter)
{
	os::fs::filebuf StreamBuffer(TreeFile, std::ios::in);
	std::istream Stream(&StreamBuffer);
	Stream.exceptions(Stream.badbit | Stream.failbit);
	read_tree_lines(Stream, Inserter);
}

static void write_tree_lines(std::ranges::range auto const& Container, size_t const Offset, function_ref<void(string_view)> const Write)
{
	std::vector<string_view> Parents;

	for (const auto& i: Container)
	{
		const auto FullName = string_view(i);
		if (Offset > FullName.size())
			throw far_exception(L"Invalid tree path"sv);

		const auto Name = FullName.substr(Offset);
		if (Name.empty() || Name.front() != path::separator || Name.find(L'/') != string::npos)
			throw far_exception(L"Invalid tree path"sv);

		if (Parents.empty())
		{
			if (Name != L"\\"sv)
				throw far_exception(L"Missing tree root"sv);

			Write(L"0 \\"sv);
			Parents.emplace_back(Name);
			continue;
		}

		const auto Pos = Name.rfind(path::separator);
		if (Pos + 1 == Name.size())
			throw far_exception(L"Invalid tree path"sv);

		const auto Parent = Pos? Name.substr(0, Pos) : Name.substr(0, 1);
		while (Parents.size() > 1 && !equal_icase(Parents.back(), Parent))
			Parents.pop_back();

		if (!equal_icase(Parents.back(), Parent))
			throw far_exception(L"Missing tree parent"sv);

		Write(far::format(L"{} {}"sv, Parents.size(), Name.substr(Pos + 1)));
		Parents.push_back(Name);
	}

	if (Parents.empty())
		throw far_exception(L"Missing tree root"sv);
}

static void write_tree(string_view const Name, std::ranges::range auto const& Container, size_t offset)
{
	// получим и сразу сбросим атрибуты (если получится)
	const auto SavedAttributes = os::fs::get_file_attributes(Name);

	if (SavedAttributes != INVALID_FILE_ATTRIBUTES && !os::fs::set_file_attributes(Name, FILE_ATTRIBUTE_NORMAL)) //BUGBUG
	{
		LOGWARNING(L"set_file_attributes({}): {}"sv, Name, os::last_error());
	}

	std::optional<error_state_ex> ErrorState;
	auto Opened = false;

	if (auto TreeFile = OpenTreeFile(Name, true))
	{
		Opened = true;
		try
		{
			os::fs::filebuf StreamBuffer(TreeFile, std::ios::out);
			std::ostream Stream(&StreamBuffer);
			Stream.exceptions(Stream.badbit | Stream.failbit);
			encoding::writer Writer(Stream, CP_UTF16LE, false);
			const auto Eol = eol::system.str();

			write_tree_lines(Container, offset, [&](const string_view Line)
			{
				Writer.write(Line, Eol);
			});

			Stream.flush();

			if (SavedAttributes != INVALID_FILE_ATTRIBUTES && !os::fs::set_file_attributes(Name, SavedAttributes)) //BUGBUG
			{
				LOGWARNING(L"set_file_attributes({}): {}"sv, Name, os::last_error());
			}
		}
		catch (far_exception const& e)
		{
			ErrorState = static_cast<error_state_ex const&>(e);
		}
		catch (std::exception const& e)
		{
			ErrorState.emplace(os::last_error(), encoding::utf8::get_chars(e.what()));
		}

		TreeFile.SetEnd();
		TreeFile.Close();
	}
	else
	{
		ErrorState = os::last_error();
	}

	if (ErrorState)
	{
		if (Opened && !os::fs::delete_file(Name)) // BUGBUG
		{
			LOGWARNING(L"delete_file({}): {}"sv, Name, os::last_error());
		}
		else if (!Opened && SavedAttributes != INVALID_FILE_ATTRIBUTES && !os::fs::set_file_attributes(Name, SavedAttributes))
		{
			LOGWARNING(L"set_file_attributes({}): {}"sv, Name, os::last_error());
		}

		if (!Global->WindowManager->ManagerIsDown())
			Message(MSG_WARNING, *ErrorState,
				msg(lng::MError),
				{
					msg(lng::MCannotSaveTree),
					string(Name)
				},
				{ lng::MOk });
	}
}

bool TreeList::ReadTree()
{
	m_ReadingTree = true;
	SCOPE_EXIT{ m_ReadingTree = false; };

	ScanTree ScTree(false, true, -1);
	os::fs::find_data fdata;
	string strFullName;
	FlushCache();
	SaveState();
	GetRoot();

	const auto PrevCurFile = std::exchange(m_CurFile, 0);

	m_ListData.clear();
	m_ListData.reserve(4096);

	m_ListData.emplace_back(m_Root);

	auto Aborted = false;
	TreeStartTime = std::chrono::steady_clock::now();
	SCOPED_ACTION(RefreshWindowManager)(ScrX, ScrY);
	ScTree.SetFindPath(m_Root, L"*"sv);
	LastScrX = ScrX;
	LastScrY = ScrY;
	SCOPED_ACTION(taskbar::indeterminate);
	SCOPED_ACTION(wakeful);
	tree_progress const TreeProgress;
	time_check TimeCheck;

	while (ScTree.GetNextName(fdata,strFullName))
	{
		if (!(fdata.Attributes & FILE_ATTRIBUTE_DIRECTORY))
			continue;

		m_ListData.emplace_back(strFullName);

		if (TimeCheck)
		{
			// BUGBUG, Dialog calls Commit, TreeList redraws and crashes.
			if (CheckForEscAndConfirmAbort())
			{
				Aborted = true;
				break;
			}

			TreeProgress.update(m_ListData.size());
		}
	}

	if (Aborted && m_ModalMode)
	{
		m_ListData.clear();
		RestoreState();
		return false;
	}

	std::ranges::sort(m_ListData, tree_path_less, &TreeItem::strName);

	if (!FillLastData())
		return false;

	if (!Aborted)
		SaveTreeFile();

	m_CurFile = PrevCurFile;
	return true;
}

void TreeList::SaveTreeFile() const
{
	if (m_ListData.size() < static_cast<size_t>(Global->Opt->Tree.MinTreeCount))
		return;

	const auto RootLength = m_Root.empty()? 0 : m_Root.size() - 1;
	string strName;
	if (!GetCacheTreeName(m_Root, strName, true))
	{
		LOGWARNING(L"Cannot determine tree cache name for {}: {}"sv, m_Root, os::last_error());
		return;
	}

	write_tree(strName, m_ListData, RootLength);
}

void TreeList::GetRoot()
{
	m_Root = extract_root_directory(GetRootPanel()->GetCurDir());
}

panel_ptr TreeList::GetRootPanel()
{
	panel_ptr RootPanel;

	if (m_ModalMode) // watch out, Parent() in nullptr
	{
		if (m_ModalMode==MODALTREE_ACTIVE)
			RootPanel = Global->CtrlObject->Cp()->ActivePanel();
		else if (m_ModalMode==MODALTREE_FREE)
			RootPanel = shared_from_this();
		else
		{
			RootPanel = Global->CtrlObject->Cp()->PassivePanel();

			if (!RootPanel->IsVisible())
				RootPanel = Global->CtrlObject->Cp()->ActivePanel();
		}
	}
	else
		RootPanel = Parent()->GetAnotherPanel(this);

	return RootPanel;
}

void TreeList::SyncDir()
{
	const auto AnotherPanel = GetRootPanel();
	const auto strPanelDir = AnotherPanel->GetCurDir();

	if (!strPanelDir.empty())
	{
		if (AnotherPanel->GetType() == panel_type::FILE_PANEL)
		{
			if (!SetDirPosition(strPanelDir))
			{
				ReadSubTree(strPanelDir);
				ReadTreeFile();
				SetDirPosition(strPanelDir);
			}
		}
		else
			SetDirPosition(strPanelDir);
	}
}

static bool PrepareTreeData(std::span<TreeItem> const ListData, const string_view Root)
{
	const auto RootLength = Root.empty()? 0 : Root.size() - 1;
	std::vector<size_t> Parents;

	for (size_t Index = 1, size = ListData.size(); Index < size; ++Index)
	{
		auto& Item = ListData[Index];
		if (Item.strName.size() < RootLength)
			return false;

		Item.Depth = static_cast<size_t>(std::ranges::count(Item.strName | std::views::drop(RootLength), path::separator));
		Item.Parent = string::npos;
		Item.Last = true;
		if (!Item.Depth)
			return false;

		while (!Parents.empty() && ListData[Parents.back()].Depth >= Item.Depth)
		{
			auto& Previous = ListData[Parents.back()];
			if (Previous.Depth == Item.Depth)
			{
				const auto Pos = Previous.strName.rfind(path::separator);
				const auto PathLength = Pos == string::npos? 0 : Pos + 1;
				Previous.Last = !starts_with_icase(Item.strName, string_view(Previous.strName).substr(0, PathLength));
			}
			Parents.pop_back();
		}

		if (!Parents.empty())
			Item.Parent = Parents.back();

		Parents.push_back(Index);
	}
	return true;
}

bool TreeList::FillLastData()
{
	return PrepareTreeData(m_ListData, m_Root);
}

long long TreeList::VMProcess(int OpCode, void* vParam, long long iParam)
{
	switch (OpCode)
	{
		case MCODE_C_EMPTY:
			return m_ListData.empty();
		case MCODE_C_EOF:
			return static_cast<size_t>(m_CurFile) == m_ListData.size() - 1;
		case MCODE_C_BOF:
			return !m_CurFile;
		case MCODE_C_SELECTED:
			return 0;
		case MCODE_V_ITEMCOUNT:
			return m_ListData.size();
		case MCODE_V_CURPOS:
			return m_CurFile+1;
	}

	return 0;
}

bool TreeList::ProcessKey(const Manager::Key& Key)
{
	const auto LocalKey = Key();
	if (!IsVisible())
		return false;

	if (m_ListData.empty() && none_of(LocalKey, KEY_CTRLR, KEY_RCTRLR))
		return false;

	if (
		in_closed_range(KEY_CTRLSHIFT0, LocalKey, KEY_CTRLSHIFT9) ||
		in_closed_range(KEY_RCTRLSHIFT0, LocalKey, KEY_RCTRLSHIFT9)
	)
	{
		SaveShortcutFolder((LocalKey&(~(KEY_CTRL | KEY_RCTRL | KEY_SHIFT | KEY_RSHIFT))) - L'0');
		return true;
	}

	if (in_closed_range(KEY_RCTRL0, LocalKey, KEY_RCTRL9))
	{
		ExecShortcutFolder(LocalKey-KEY_RCTRL0);
		return true;
	}

	switch (LocalKey)
	{
		case KEY_F1:
			help::show(L"TreePanel"sv);
			return true;

		case KEY_SHIFTNUMENTER:
		case KEY_CTRLNUMENTER:
		case KEY_RCTRLNUMENTER:
		case KEY_SHIFTENTER:
		case KEY_CTRLENTER:
		case KEY_RCTRLENTER:
		case KEY_CTRLF:
		case KEY_RCTRLF:
		case KEY_CTRLALTINS:
		case KEY_RCTRLRALTINS:
		case KEY_CTRLRALTINS:
		case KEY_RCTRLALTINS:
		case KEY_CTRLALTNUMPAD0:
		case KEY_RCTRLRALTNUMPAD0:
		case KEY_CTRLRALTNUMPAD0:
		case KEY_RCTRLALTNUMPAD0:
		{
			if (any_of(LocalKey, KEY_CTRLALTINS, KEY_RCTRLRALTINS, KEY_CTRLRALTINS, KEY_RCTRLALTINS, KEY_CTRLALTNUMPAD0, KEY_RCTRLRALTNUMPAD0, KEY_CTRLRALTNUMPAD0, KEY_RCTRLALTNUMPAD0))
			{
				SetClipboardText(Global->Opt->QuotedName & QUOTEDNAME_CLIPBOARD?
					QuoteSpace(m_ListData[m_CurFile].strName) :
					m_ListData[m_CurFile].strName
				);
			}
			else
			{
				if (any_of(LocalKey, KEY_SHIFTENTER, KEY_SHIFTNUMENTER))
				{
					OpenFolderInShell(m_ListData[m_CurFile].strName);
				}
				else
				{
					Parent()->GetCmdLine()->InsertString((
						Global->Opt->QuotedName & QUOTEDNAME_INSERT?
							QuoteSpace(m_ListData[m_CurFile].strName) :
							m_ListData[m_CurFile].strName
					) + L' ');
				}
			}

			return true;
		}
		case KEY_CTRLBACKSLASH:
		case KEY_RCTRLBACKSLASH:
		{
			m_CurFile=0;
			ProcessEnter();
			return true;
		}
		case KEY_NUMENTER:
		case KEY_ENTER:
		{
			if (!m_ModalMode && !Parent()->GetCmdLine()->GetString().empty())
				break;

			ProcessEnter();
			return true;
		}
		case KEY_F4:
		case KEY_CTRLA:
		case KEY_RCTRLA:
		{
			if (SetCurPath())
				ShellSetFileAttributes(this);

			return true;
		}
		case KEY_CTRLR:
		case KEY_RCTRLR:
		{
			ReadTree();

			if (!m_ListData.empty())
				SyncDir();

			Redraw();
			break;
		}
		case KEY_SHIFTF5:
		case KEY_SHIFTF6:
		{
			if (SetCurPath())
			{
				int ToPlugin = 0;
				Copy(shared_from_this(), LocalKey == KEY_SHIFTF6, false, true, true, ToPlugin, nullptr);
			}

			return true;
		}
		case KEY_F5:
		case KEY_DRAGCOPY:
		case KEY_F6:
		case KEY_ALTF6:
		case KEY_RALTF6:
		case KEY_DRAGMOVE:
		{
			if (!m_ListData.empty() && SetCurPath())
			{
				const auto AnotherPanel = Parent()->GetAnotherPanel(this);
				const auto Ask = none_of(LocalKey, KEY_DRAGCOPY, KEY_DRAGMOVE) || Global->Opt->Confirm.Drag;
				const auto Move = any_of(LocalKey, KEY_F6, KEY_DRAGMOVE);

				const auto UseInternalCommand = [&]
				{
					const auto Handle = AnotherPanel->GetPluginHandle();
					OpenPanelInfo Info;
					Global->CtrlObject->Plugins->GetOpenPanelInfo(Handle, &Info);
					return PluginManager::UseInternalCommand(Handle, PLUGIN_FARPUTFILES, Info);
				};

				int ToPlugin = AnotherPanel->GetMode() == panel_mode::PLUGIN_PANEL && AnotherPanel->IsVisible() && !UseInternalCommand();
				const auto IsAltF6 = any_of(LocalKey, KEY_ALTF6, KEY_RALTF6);
				const auto Link = IsAltF6 && !ToPlugin;

				if (IsAltF6 && !Link) // молча отвалим :-)
					return true;

				{
					Copy(shared_from_this(), Move, Link, false, Ask, ToPlugin, nullptr);
				}

				if (ToPlugin)
				{
					PluginPanelItemHolderHeap Item;
					const auto hAnotherPlugin = AnotherPanel->GetPluginHandle();
					if (FileList::FileNameToPluginItem(m_ListData[m_CurFile].strName, Item))
					{
						const auto PutCode = Global->CtrlObject->Plugins->PutFiles(hAnotherPlugin, { &Item.Item, 1 }, Move, 0);

						if (PutCode == 1 || PutCode == 2)
							AnotherPanel->SetPluginModified();
						if (Move)
							ReadSubTree(m_ListData[m_CurFile].strName);

						Update(0);
						Redraw();
						AnotherPanel->Update(UPDATE_KEEP_SELECTION);
						AnotherPanel->Redraw();
					}
				}
			}

			return true;
		}
		case KEY_F7:
		{
			if (SetCurPath())
				ShellMakeDir(this);

			return true;
		}
		/*
		  Удаление                                   Shift-Del, Shift-F8, F8

		  Удаление файлов и папок. F8 и Shift-Del удаляют все выбранные
		 файлы, Shift-F8 - только файл под курсором. Shift-Del всегда удаляет
		 файлы, не используя Корзину (Recycle Bin). Использование Корзины
		 командами F8 и Shift-F8 зависит от конфигурации.

		  Уничтожение файлов и папок                                 Alt-Del
		*/
		case KEY_F8:
		case KEY_SHIFTDEL:
		case KEY_SHIFTNUMDEL:
		case KEY_SHIFTDECIMAL:
		case KEY_ALTNUMDEL:
		case KEY_RALTNUMDEL:
		case KEY_ALTDECIMAL:
		case KEY_RALTDECIMAL:
		case KEY_ALTDEL:
		case KEY_RALTDEL:
		{
			if (SetCurPath())
			{
				Delete(shared_from_this(),
					any_of(LocalKey, KEY_SHIFTDEL, KEY_SHIFTNUMDEL, KEY_SHIFTDECIMAL)? delete_type::remove :
					any_of(LocalKey, KEY_ALTDEL, KEY_RALTDEL, KEY_ALTNUMDEL, KEY_RALTNUMDEL, KEY_ALTDECIMAL, KEY_RALTDECIMAL)? delete_type::erase :
					Global->Opt->DeleteToRecycleBin? delete_type::recycle : delete_type::remove);
				// Надобно не забыть обновить противоположную панель...
				const auto AnotherPanel = Parent()->GetAnotherPanel(this);
				AnotherPanel->Update(UPDATE_KEEP_SELECTION);
				AnotherPanel->Redraw();

				if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
					ProcessKey(Manager::Key(KEY_ENTER));
			}

			return true;
		}
		case KEY_MSWHEEL_UP:
		case(KEY_MSWHEEL_UP | KEY_ALT):
		case(KEY_MSWHEEL_UP | KEY_RALT):
		{
			Scroll(-static_cast<int>((LocalKey == KEY_MSWHEEL_UP? get_wheel_scroll_lines(Global->Opt->MsWheelDelta) : 1) * Key.NumberOfWheelEvents()));
			return true;
		}
		case KEY_MSWHEEL_DOWN:
		case(KEY_MSWHEEL_DOWN | KEY_ALT):
		case(KEY_MSWHEEL_DOWN | KEY_RALT):
		{
			Scroll(static_cast<int>((LocalKey == KEY_MSWHEEL_DOWN? get_wheel_scroll_lines(Global->Opt->MsWheelDelta) : 1) * Key.NumberOfWheelEvents()));
			return true;
		}
		case KEY_MSWHEEL_LEFT:
		case(KEY_MSWHEEL_LEFT | KEY_ALT):
		case(KEY_MSWHEEL_LEFT | KEY_RALT):
		{
			const auto Roll = (LocalKey == KEY_MSWHEEL_LEFT? get_wheel_scroll_chars(Global->Opt->MsHWheelDelta) : 1) * Key.NumberOfWheelEvents();
			repeat(Roll, [&]{ ProcessKey(Manager::Key(KEY_LEFT));});
			return true;
		}
		case KEY_MSWHEEL_RIGHT:
		case(KEY_MSWHEEL_RIGHT | KEY_ALT):
		case(KEY_MSWHEEL_RIGHT | KEY_RALT):
		{
			const auto Roll = (LocalKey == KEY_MSWHEEL_RIGHT? get_wheel_scroll_chars(Global->Opt->MsHWheelDelta) : 1) * Key.NumberOfWheelEvents();
			repeat(Roll, [&]{ ProcessKey(Manager::Key(KEY_RIGHT));});
			return true;
		}
		case KEY_HOME:        case KEY_NUMPAD7:
		{
			ToBegin();

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));

			return true;
		}
		case KEY_ADD: // OFM: Gray+/Gray- navigation
		{
			m_CurFile=GetNextNavPos();

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));
			else
				DisplayTree(true);

			return true;
		}
		case KEY_SUBTRACT: // OFM: Gray+/Gray- navigation
		{
			m_CurFile=GetPrevNavPos();

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));
			else
				DisplayTree(true);

			return true;
		}
		case KEY_END:         case KEY_NUMPAD1:
		{
			ToEnd();

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));

			return true;
		}
		case KEY_UP:          case KEY_NUMPAD8:
		{
			Up(1);

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));

			return true;
		}
		case KEY_DOWN:        case KEY_NUMPAD2:
		{
			Down(1);

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));

			return true;
		}
		case KEY_PGUP:        case KEY_NUMPAD9:
		{
			m_CurTopFile -= m_Where.height() - 4 - (m_ModalMode != 0);
			m_CurFile -= m_Where.height() - 4 - (m_ModalMode != 0);
			DisplayTree(true);

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));

			return true;
		}
		case KEY_PGDN:        case KEY_NUMPAD3:
		{
			m_CurTopFile += m_Where.height() - 4 - (m_ModalMode != 0);
			m_CurFile += m_Where.height() - 4 - (m_ModalMode != 0);
			DisplayTree(true);

			if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
				ProcessKey(Manager::Key(KEY_ENTER));

			return true;
		}

		case KEY_APPS:
		case KEY_SHIFTAPPS:
		{
			//вызовем EMenu если он есть
			if (Global->CtrlObject->Plugins->FindPlugin(Global->Opt->KnownIDs.Emenu.Id))
			{
				Global->CtrlObject->Plugins->CallPlugin(Global->Opt->KnownIDs.Emenu.Id, OPEN_FILEPANEL, ToPtr(1)); // EMenu Plugin :-)
			}
			return true;
		}

		default:
			if ((LocalKey>=KEY_ALT_BASE+0x01 && LocalKey<=KEY_ALT_BASE+65535) || (LocalKey>=KEY_RALT_BASE+0x01 && LocalKey<=KEY_RALT_BASE+65535) ||
			        (LocalKey>=KEY_ALTSHIFT_BASE+0x01 && LocalKey<=KEY_ALTSHIFT_BASE+65535) || (LocalKey>=KEY_RALTSHIFT_BASE+0x01 && LocalKey<=KEY_RALTSHIFT_BASE+65535))
			{
				FastFind(Key);

				if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
					ProcessKey(Manager::Key(KEY_ENTER));
			}
			else
				break;

			return true;
	}

	return false;
}

int TreeList::GetNextNavPos() const
{
	int NextPos=m_CurFile;

	if (static_cast<size_t>(m_CurFile) + 1 < m_ListData.size())
	{
		const auto CurDepth = m_ListData[m_CurFile].Depth;

		for (const auto I: std::views::iota(static_cast<size_t>(m_CurFile + 1), m_ListData.size()))
		{
			if (m_ListData[I].Depth == CurDepth)
			{
				NextPos = static_cast<int>(I);
				break;
			}
		}
	}

	return NextPos;
}

int TreeList::GetPrevNavPos() const
{
	int PrevPos=m_CurFile;

	if (m_CurFile-1 > 0)
	{
		const auto CurDepth = m_ListData[m_CurFile].Depth;

		for (int I=m_CurFile-1; I > 0; --I)
			if (m_ListData[I].Depth == CurDepth)
			{
				PrevPos=I;
				break;
			}
	}

	return PrevPos;
}

void TreeList::ToBegin()
{
	m_CurFile = 0;
	DisplayTree(true);
}

void TreeList::ToEnd()
{
	m_CurFile = m_ListData.empty()? 0 : static_cast<int>(m_ListData.size() - 1);
	DisplayTree(true);
}

void TreeList::Up(int Count)
{
	m_CurFile-=Count;
	DisplayTree(true);
}

void TreeList::Down(int Count)
{
	m_CurFile+=Count;
	DisplayTree(true);
}

void TreeList::Scroll(int Count)
{
	m_CurFile+=Count;
	m_CurTopFile+=Count;
	DisplayTree(true);
}

void TreeList::CorrectPosition()
{
	if (m_ListData.empty())
	{
		m_CurFile=m_CurTopFile=0;
		return;
	}

	const auto Height = m_Where.height() - 4 - (m_ModalMode != 0);

	if (m_CurTopFile+Height > static_cast<int>(m_ListData.size()))
		m_CurTopFile = static_cast<int>(m_ListData.size() - Height);

	if (m_CurFile<0)
		m_CurFile=0;

	if (m_CurFile > static_cast<int>(m_ListData.size() - 1))
		m_CurFile = static_cast<int>(m_ListData.size() - 1);

	if (m_CurTopFile<0)
		m_CurTopFile=0;

	if (m_CurTopFile > static_cast<int>(m_ListData.size() - 1))
		m_CurTopFile = static_cast<int>(m_ListData.size() - 1);

	if (m_CurFile<m_CurTopFile)
		m_CurTopFile=m_CurFile;

	if (m_CurFile>m_CurTopFile+Height-1)
		m_CurTopFile=m_CurFile-(Height-1);
}

bool TreeList::SetCurDir(string_view const NewDir, bool const ClosePanel, bool const IsUpdated, bool const Silent)
{
	if (m_ListData.empty())
		Update(0);

	if (!m_ListData.empty() && !SetDirPosition(NewDir))
	{
		Update(0);
		SetDirPosition(NewDir);
	}

	if (IsFocused())
	{
		Parent()->GetCmdLine()->SetCurDir(NewDir);
		Parent()->GetCmdLine()->Show();
	}

	return true; //???
}

bool TreeList::SetDirPosition(string_view const NewDir)
{
	for (const auto& [Item, Index]: enumerate(m_ListData))
	{
		if (!equal_icase(NewDir, Item.strName))
			continue;

		m_WorkDir = Index;
		m_CurFile = static_cast<int>(Index);
		m_CurTopFile = m_CurFile - (m_Where.height() - 2) / 2;
		CorrectPosition();
		return true;
	}

	return false;
}

const string& TreeList::GetCurDir() const
{
	if (m_ListData.empty())
	{
		if (m_ModalMode == MODALTREE_FREE)
			return m_Root;
		else
			return m_Empty;
	}
	else
		return m_ListData[m_CurFile].strName; //BUGBUG
}

bool TreeList::ProcessMouse(const MOUSE_EVENT_RECORD *MouseEvent)
{
	if (!IsMouseInClientArea(MouseEvent))
		return false;

	// If ownerless then it's Find Folder, nothing to drag
	if (m_Owner.lock() && Panel::ProcessMouseDrag(MouseEvent))
		return true;

	if (!(MouseEvent->dwButtonState & MOUSE_ANY_BUTTON_PRESSED))
		return false;

	const auto OldFile = m_CurFile;

	if (Global->Opt->ShowPanelScrollbar && IntKeyState.MousePos.x == m_Where.right &&
	        (MouseEvent->dwButtonState & 1) && !IsDragging())
	{
		const auto ScrollY = m_Where.top + 1;
		const auto Height = m_Where.height() - 4;

		if (IntKeyState.MousePos.y == ScrollY)
		{
			// Press and hold the [▲] button
			while_mouse_button_pressed([&](DWORD const Button)
			{
				if (Button != FROM_LEFT_1ST_BUTTON_PRESSED)
					return false;

				ProcessKey(Manager::Key(KEY_UP));
				return true;
			});

			if (!m_ModalMode)
				Parent()->SetActivePanel(this);

			return true;
		}

		if (IntKeyState.MousePos.y == ScrollY + Height - 1)
		{
			// Press and hold the [▼] button
			while_mouse_button_pressed([&](DWORD const Button)
			{
				if (Button != FROM_LEFT_1ST_BUTTON_PRESSED)
					return false;

				ProcessKey(Manager::Key(KEY_DOWN));
				return true;
			});

			if (!m_ModalMode)
				Parent()->SetActivePanel(this);

			return true;
		}

		if (IntKeyState.MousePos.y > ScrollY && IntKeyState.MousePos.y < ScrollY + Height - 1 && Height>2)
		{
			m_CurFile = static_cast<int>(m_ListData.size() - 1) * (IntKeyState.MousePos.y - ScrollY) / (Height - 2);
			DisplayTree(true);

			if (!m_ModalMode)
				Parent()->SetActivePanel(this);

			return true;
		}
	}

	// BUGBUG
	if (!(MouseEvent->dwButtonState & 3))
		return false;

	if (MouseEvent->dwMousePosition.Y > m_Where.top && MouseEvent->dwMousePosition.Y < m_Where.bottom - 2)
	{
		if (!m_ModalMode)
			Parent()->SetActivePanel(this);

		MoveToMouse(MouseEvent);
		DisplayTree(true);

		if (m_ListData.empty())
			return true;

		if (
			((MouseEvent->dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) && MouseEvent->dwEventFlags == DOUBLE_CLICK) ||
			((MouseEvent->dwButtonState & RIGHTMOST_BUTTON_PRESSED) && IsMouseButtonEvent(MouseEvent->dwEventFlags)) ||
			(OldFile!=m_CurFile && Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
		)
		{
			const auto control = MouseEvent->dwControlKeyState & (SHIFT_PRESSED | LEFT_ALT_PRESSED | LEFT_CTRL_PRESSED | RIGHT_ALT_PRESSED | RIGHT_CTRL_PRESSED);

			//вызовем EMenu если он есть
			if (!Global->Opt->RightClickSelect && MouseEvent->dwButtonState == RIGHTMOST_BUTTON_PRESSED && (control == 0 || control == SHIFT_PRESSED) && Global->CtrlObject->Plugins->FindPlugin(Global->Opt->KnownIDs.Emenu.Id))
			{
				Global->CtrlObject->Plugins->CallPlugin(Global->Opt->KnownIDs.Emenu.Id, OPEN_FILEPANEL, nullptr); // EMenu Plugin :-)
				return true;
			}

			ProcessEnter();
			return true;
		}

		return true;
	}

	if (MouseEvent->dwMousePosition.Y <= m_Where.top + 1 || MouseEvent->dwMousePosition.Y >= m_Where.bottom - 2)
	{
		if (!m_ModalMode)
			Parent()->SetActivePanel(this);

		if (m_ListData.empty())
			return true;

		while_mouse_button_pressed([&](DWORD)
		{
			if (IntKeyState.MousePos.y <= m_Where.top + 1)
				Up(1);
			else if (IntKeyState.MousePos.y >= m_Where.bottom - 2)
				Down(1);

			return true;
		});

		if (Global->Opt->Tree.AutoChangeFolder && !m_ModalMode)
			ProcessKey(Manager::Key(KEY_ENTER));

		return true;
	}

	return false;
}

void TreeList::MoveToMouse(const MOUSE_EVENT_RECORD *MouseEvent)
{
	m_CurFile = m_CurTopFile + MouseEvent->dwMousePosition.Y - m_Where.top - 1;
	CorrectPosition();
}

void TreeList::ProcessEnter()
{
	const auto& CurPtr = m_ListData[m_CurFile];

	if (os::fs::is_directory(CurPtr.strName))
	{
		if (!m_ModalMode && FarChDir(CurPtr.strName))
		{
			const auto AnotherPanel=GetRootPanel();
			SetCurDir(CurPtr.strName,true);
			Show();
			AnotherPanel->SetCurDir(CurPtr.strName,true);
			AnotherPanel->Redraw();
		}
	}
	else
	{
		DelTreeName(CurPtr.strName);
		Update(UPDATE_KEEP_SELECTION);
		Show();
	}
}

bool TreeList::ReadTreeFile()
{
	m_ReadingTree = true;
	SCOPE_EXIT{ m_ReadingTree = false; };

	const size_t RootLength = m_Root.empty()? 0 : m_Root.size() - 1;

	FlushCache();

	string TreeName;
	if (!GetCacheTreeName(m_Root, TreeName, false))
	{
		LOGWARNING(L"Cannot determine tree cache name for {}: {}"sv, m_Root, os::last_error());
		return false;
	}

	auto TreeFile = OpenTreeFile(TreeName, false);
	if (!TreeFile)
		return false;

	m_ListData.clear();

	try
	{
		read_tree(TreeFile, [&](const string_view Name)
		{
			m_ListData.emplace_back(string_view(m_Root).substr(0, RootLength) + Name);
		});
	}
	catch (std::exception const& e)
	{
		m_ListData.clear();

		LOGWARNING(L"{}"sv, e);
	}

	TreeFile.Close();

	if (m_ListData.empty())
		return false;

	return FillLastData();
}

bool TreeList::GetPlainString(string& Dest, int ListPos, os::chrono::time_point CurrentTime) const
{
	Dest.clear();

	if constexpr (features::mantis_698)
	{
		if (static_cast<size_t>(ListPos) < m_ListData.size())
		{
			Dest = m_ListData[ListPos].strName;
			return true;
		}
	}

	return false;
}

bool TreeList::FindPartName(string_view const Name,int Next,int Direct)
{
	const auto strMask = exclude_sets(Name + L'*');

	for (int i=m_CurFile+(Next?Direct:0); i >= 0 && static_cast<size_t>(i) < m_ListData.size(); i+=Direct)
	{
		if (CmpName(strMask, m_ListData[i].strName, true, i == m_CurFile))
		{
			m_CurFile=i;
			m_CurTopFile = m_CurFile - (m_Where.height() - 2) / 2;
			DisplayTree(true);
			return true;
		}
	}

	for (size_t i=(Direct > 0)?0:m_ListData.size()-1; (Direct > 0) ? i < static_cast<size_t>(m_CurFile):i > static_cast<size_t>(m_CurFile); i+=Direct)
	{
		if (CmpName(strMask, m_ListData[i].strName, true))
		{
			m_CurFile=static_cast<int>(i);
			m_CurTopFile = m_CurFile - (m_Where.height() - 2) / 2;
			DisplayTree(true);
			return true;
		}
	}

	return false;
}

size_t TreeList::GetSelCount() const
{
	return 1;
}

bool TreeList::GetSelName(string *Name, string *ShortName, os::fs::find_data *fd)
{
	if (!Name)
	{
		m_GetSelPosition=0;
		return true;
	}

	if (!m_GetSelPosition)
	{
		*Name = GetCurDir();

		if (ShortName )
			*ShortName = *Name;

		if (fd)
			fd->Attributes = FILE_ATTRIBUTE_DIRECTORY;

		m_GetSelPosition++;
		return true;
	}

	m_GetSelPosition=0;
	return false;
}

bool TreeList::GetCurName(string &strName, string &strShortName) const
{
	if (m_ListData.empty())
		return false;

	strName = m_ListData[m_CurFile].strName;
	strShortName = strName;
	return true;
}

void TreeList::AddTreeName(const string_view Name)
{
	if (!Global->Opt->Tree.Enable)
		return;

	if (Name.empty())
		return;

	const auto strFullName = ConvertNameToFull(Name);
	const auto strRoot = extract_root_directory(strFullName);
	const auto NamePart = string_view(strFullName).substr(strRoot.size() - 1);

	if (!ContainsSlash(NamePart))
		return;

	ReadCache(strRoot);
	TreeCache().add(NamePart);
}

void TreeList::DelTreeName(const string_view Name)
{
	if (!Global->Opt->Tree.Enable)
		return;

	if (Name.empty())
		return;

	const auto strFullName = ConvertNameToFull(Name);
	const auto strRoot = extract_root_directory(strFullName);
	const auto NamePart = string_view(strFullName).substr(strRoot.size() - 1);

	ReadCache(strRoot);
	TreeCache().remove(NamePart);
}

void TreeList::RenTreeName(string_view const SrcName, string_view const DestName)
{
	if (!Global->Opt->Tree.Enable)
		return;

	const auto strSrcRoot = extract_root_directory(ConvertNameToFull(SrcName));
	const auto strDestRoot = extract_root_directory(ConvertNameToFull(DestName));

	if (!equal_icase(strSrcRoot, strDestRoot))
	{
		DelTreeName(SrcName);
		ReadSubTree(DestName);
		return;
	}

	const auto SrcNamePart = SrcName.substr(strSrcRoot.size() - 1);
	const auto DestNamePart = DestName.substr(strDestRoot.size() - 1);
	ReadCache(strSrcRoot);

	TreeCache().rename(SrcNamePart, DestNamePart);
}

void TreeList::ReadSubTree(string_view const Path)
{
	if (!os::fs::is_directory(Path))
		return;

	ScanTree ScTree(false, true, -1);

	const auto strDirName = ConvertNameToFull(Path);
	AddTreeName(strDirName);
	ScTree.SetFindPath(strDirName, L"*"sv);
	LastScrX = ScrX;
	LastScrY = ScrY;

	os::fs::find_data fdata;
	string strFullName;
	int Count = 0;

	tree_progress const TreeProgress;
	time_check TimeCheck;

	while (ScTree.GetNextName(fdata, strFullName))
	{
		if (!(fdata.Attributes & FILE_ATTRIBUTE_DIRECTORY))
			continue;

		AddTreeName(strFullName);
		++Count;

		if (TimeCheck)
		{
			if (CheckForEscAndConfirmAbort())
				break;

			TreeProgress.update(Count);
		}
	}
}

void TreeList::ClearCache()
{
	TreeCache().clear();
}

void TreeList::ReadCache(string_view const TreeRoot)
{
	if (!Global->Opt->Tree.Enable)
		return;

	string strTreeName;
	if (!GetCacheTreeName(TreeRoot, strTreeName, false))
	{
		LOGWARNING(L"Cannot determine tree cache name for {}: {}"sv, TreeRoot, os::last_error());
		FlushCache();
		return;
	}
	if (strTreeName == TreeCache().GetTreeName())
		return;

	if (!TreeCache().empty())
		FlushCache();

	const auto TreeFile = OpenTreeFile(strTreeName, false);
	if (!TreeFile)
	{
		ClearCache();
		return;
	}

	TreeCache().SetTreeName(TreeFile.GetName());

	try
	{
		read_tree(TreeFile, [](const string_view Name)
		{
			TreeCache().add(Name);
		});
	}
	catch (std::exception const& e)
	{
		ClearCache();
		LOGERROR(L"{}"sv, e);
		return;
	}
}

void TreeList::FlushCache()
{
	if (!Global->Opt->Tree.Enable)
		return;

	if (!TreeCache().GetTreeName().empty())
	{
		write_tree(TreeCache().GetTreeName(), TreeCache(), 0);
	}
	ClearCache();
}

void TreeList::UpdateViewPanel()
{
	if (!m_ModalMode)
	{
		const auto AnotherPanel = std::dynamic_pointer_cast<QuickView>(GetRootPanel());
		if (AnotherPanel && SetCurPath())
		{
			AnotherPanel->ShowFile(GetCurDir(), nullptr, false, nullptr);
		}
	}
}

bool TreeList::GoToFile(long idxItem)
{
	if (static_cast<size_t>(idxItem) < m_ListData.size())
	{
		m_CurFile=idxItem;
		CorrectPosition();
		return true;
	}

	return false;
}

bool TreeList::GoToFile(const string_view Name, const bool OnlyPartName)
{
	return GoToFile(FindFile(Name,OnlyPartName));
}

long TreeList::FindFile(const string_view Name, const bool OnlyPartName)
{
	const auto ItemIterator = std::ranges::find_if(m_ListData, [&](TreeItem const& i)
	{
		return equal_icase(Name, OnlyPartName? PointToName(i.strName) : i.strName);
	});

	return ItemIterator == m_ListData.cend()? -1 : ItemIterator - m_ListData.cbegin();
}

long TreeList::FindFirst(string_view const Name)
{
	return FindNext(0, Name);
}

long TreeList::FindNext(int StartPos, string_view const Name)
{
	if (static_cast<size_t>(StartPos) < m_ListData.size())
	{
		const auto ItemIterator = std::ranges::find_if(m_ListData, [&](TreeItem const& i)
		{
			return CmpName(Name, i.strName, true) && !IsParentDirectory(i.strName);
		});

		if (ItemIterator != m_ListData.cend())
			return static_cast<long>(ItemIterator - m_ListData.cbegin());
	}

	return -1;
}

size_t TreeList::GetFileCount() const
{
	return m_ListData.size();
}

bool TreeList::GetFileName(string &strName, int const Pos, os::fs::attributes& FileAttr) const
{
	if (Pos < 0 || static_cast<size_t>(Pos) >= m_ListData.size())
		return false;

	strName = m_ListData[Pos].strName;
	FileAttr = FILE_ATTRIBUTE_DIRECTORY | os::fs::get_file_attributes(m_ListData[Pos].strName);
	return true;
}

void TreeList::OnFocusChange(bool Get)
{
	if (!Get && static_cast<size_t>(m_CurFile) < m_ListData.size())
	{
		if (!os::fs::exists(m_ListData[m_CurFile].strName))
		{
			DelTreeName(m_ListData[m_CurFile].strName);
			Update(UPDATE_KEEP_SELECTION);
		}
	}

	Panel::OnFocusChange(Get);
}

void TreeList::UpdateKeyBar()
{
	auto& Keybar = Parent()->GetKeybar();
	Keybar.SetLabels(lng::MKBTreeF1);
	Keybar.SetCustomLabels(KBA_TREE);
}

void TreeList::RefreshTitle()
{
	m_Title = L'{';
	if (!m_ListData.empty())
	{
		append(m_Title, m_ListData[m_CurFile].strName, L" - "sv);
	}
	append(m_Title, msg(m_ModalMode? lng::MFindFolderTitle : lng::MTreeTitle), L'}');
}

const string* TreeList::GetItem(size_t Index) const
{
	if (static_cast<int>(Index) == -1 || static_cast<int>(Index) == -2)
		Index=GetCurrentPos();

	if (Index>= m_ListData.size())
		return nullptr;

	return &m_ListData[Index].strName;
}

int TreeList::GetCurrentPos() const
{
	return m_CurFile;
}

bool TreeList::SaveState()
{
	m_SavedListData.clear();
	m_SavedWorkDir=0;

	if (!m_ListData.empty())
	{
		m_SavedListData = std::move(m_ListData);
		tempTreeCache() = std::move(TreeCache());
		m_SavedWorkDir=m_WorkDir;
		return true;
	}

	return false;
}

bool TreeList::RestoreState()
{
	m_ListData.clear();

	m_WorkDir=0;

	if (!m_SavedListData.empty())
	{
		m_ListData = std::move(m_SavedListData);
		TreeCache() = std::move(tempTreeCache());
		tempTreeCache().clear();
		m_WorkDir=m_SavedWorkDir;
		return true;
	}

	return false;
}

#ifdef ENABLE_TESTS

#include "testing.hpp"

string_view const TestTreeLineSymbols[]
{
	L"| "sv,
	L"├─"sv,
	L"└─"sv,
};

static_assert(std::size(TestTreeLineSymbols) == tree_symbols::count);

TEST_CASE("tree.cache.name")
{
	const struct
	{
		string_view Directory, Root, Volume;
		uint32_t Serial;
		string_view Result;
	}
	Tests[]
	{
		{ L"C:\\profile\\tree.cache"sv, L"Q:\\"sv, L"Volume"sv,              0x12345678, L"C:\\profile\\tree.cache\\Q.Volume.12345678.tree"sv },
		{ L"C:\\profile\\tree.cache"sv, L"C:\\"sv, L""sv,                    0,          L"C:\\profile\\tree.cache\\C..00000000.tree"sv },
		{ L"C:\\profile\\tree.cache"sv, L"C:\\"sv, L"A<>|\\/\"*:?%\x0001"sv, 1,          L"C:\\profile\\tree.cache\\C.A%003C%003E%007C%005C%002F%0022%002A%003A%003F%0025%0001.00000001.tree"sv },
		{ L"C:\\profile\\tree.cache"sv, L"C:\\"sv, L"%003C"sv,               1,          L"C:\\profile\\tree.cache\\C.%0025003C.00000001.tree"sv },
		{ L"C:\\profile\\tree.cache"sv, L"\\\\server\\share\\"sv, L"Volume"sv, 1,        L"C:\\profile\\tree.cache\\server_share.Volume.00000001.tree"sv },
	};

	for (const auto& i: Tests)
		REQUIRE(make_cache_tree_name(i.Directory, i.Root, i.Volume, i.Serial) == i.Result);
}

TEST_CASE("tree.file.format")
{
	string_view const Paths[]
	{
		L"\\"sv,
		L"\\Projects"sv,
		L"\\Projects\\World Domination"sv,
		L"\\Projects\\World Domination\\Stage 1"sv,
		L"\\Projects\\World Domination\\Stage 1\\Manifesto"sv,
		L"\\Projects\\Tools"sv,
		L"\\Windows"sv,
		L"\\Windows\\System32"sv,
		L"\\Windows.old"sv,
		L"\\  ありがとう  ございます  "sv
	};

	string_view const ExpectedLines[]
	{
		L"0 \\"sv,
		L"1 Projects"sv,
		L"2 World Domination"sv,
		L"3 Stage 1"sv,
		L"4 Manifesto"sv,
		L"2 Tools"sv,
		L"1 Windows"sv,
		L"2 System32"sv,
		L"1 Windows.old"sv,
		L"1   ありがとう  ございます  "sv
	};

	std::vector<string> Lines;
	write_tree_lines(Paths, 0, [&](string_view const Line){ Lines.emplace_back(Line); });
	REQUIRE(std::ranges::equal(Lines, ExpectedLines));

	std::stringstream Stream;
	encoding::writer Writer(Stream, CP_UTF16LE, false);
	const auto Eol = eol::system.str();
	for (const auto& Line: Lines)
		Writer.write(Line, Eol);

	std::vector<string> Decoded;
	read_tree_lines(Stream, [&](string_view const Path){ Decoded.emplace_back(Path); });
	REQUIRE(std::ranges::equal(Decoded, Paths));
}

TEST_CASE("tree.file.missing.parents")
{
	string_view const ExpectedPaths[]
	{
		L"\\"sv,
		L"\\Windows"sv,
		L"\\Windows\\System32"sv,
		L"\\Windows\\System32\\config"sv,
		L"\\Windows.old"sv,
	};

	TreeListCache Cache;
	Cache.add(L"\\Windows\\System32\\config"sv);
	Cache.add(L"\\Windows.old"sv);
	REQUIRE(std::ranges::equal(Cache, ExpectedPaths));

	string_view const ExpectedLines[]
	{
		L"0 \\"sv,
		L"1 Windows"sv,
		L"2 System32"sv,
		L"3 config"sv,
		L"1 Windows.old"sv,
	};

	std::vector<string> Lines;
	write_tree_lines(Cache, 0, [&](string_view const Line){ Lines.emplace_back(Line); });
	REQUIRE(std::ranges::equal(Lines, ExpectedLines));

	string_view const FullPaths[]
	{
		L"C:\\"sv,
		L"C:\\Windows"sv,
		L"C:\\Windows\\System32"sv,
		L"C:\\Windows\\System32\\config"sv,
		L"C:\\Windows.old"sv,
	};

	Lines.clear();
	write_tree_lines(FullPaths, 2, [&](string_view const Line){ Lines.emplace_back(Line); });
	REQUIRE(std::ranges::equal(Lines, ExpectedLines));

	string_view const Incomplete[]
	{
		L"C:\\"sv,
		L"C:\\Windows\\System32"sv,
	};

	REQUIRE_THROWS_AS(write_tree_lines(Incomplete, 2, [](string_view){}), far_exception);

	string_view const WrongParent[]
	{
		L"C:\\"sv,
		L"C:\\WINNT"sv,
		L"C:\\Games\\Half-Life 3"sv,
	};

	REQUIRE_THROWS_AS(write_tree_lines(WrongParent, 2, [](string_view){}), far_exception);

	const std::vector<string_view> Empty;
	REQUIRE_THROWS_AS(write_tree_lines(Empty, 0, [](string_view){}), far_exception);
}

TEST_CASE("tree.file.invalid")
{
	string_view const Invalid[]
	{
		L""sv,
		L"unexpected\r\n"sv,
		L"0 \\\r\n2 child\r\n"sv,
		L"0 \\\r\n0 child\r\n"sv,
		L"0 \\\r\n1 a\\b\r\n"sv,
		L"0 \\\r\n9999999999999999999999999 a\r\n"sv,
	};

	for (const auto Text: Invalid)
	{
		std::stringstream Stream;
		encoding::writer Writer(Stream, CP_UTF16LE, false);
		Writer.write(Text);
		REQUIRE_THROWS_AS(read_tree_lines(Stream, [](string_view) {}), far_exception);
	}
}

TEST_CASE("tree.sort")
{
	std::vector<TreeItem> Items
	{
		{ L"C:\\Windows.old\\child"s },
		{ L"C:\\Windows\\System32\\config"s },
		{ L"C:\\Windows.old"s },
		{ L"C:\\Windows\\System32"s },
		{ L"C:\\"s },
		{ L"C:\\Windows"s },
	};

	std::ranges::sort(Items, string_sort::ordinal::less_icase, &TreeItem::strName);
	REQUIRE_FALSE(std::ranges::is_sorted(Items, tree_path_less, &TreeItem::strName));

	std::ranges::sort(Items, tree_path_less, &TreeItem::strName);
	REQUIRE(std::ranges::is_sorted(Items, tree_path_less, &TreeItem::strName));

	string_view const Expected[]
	{
		L"C:\\"sv,
		L"C:\\Windows"sv,
		L"C:\\Windows\\System32"sv,
		L"C:\\Windows\\System32\\config"sv,
		L"C:\\Windows.old"sv,
		L"C:\\Windows.old\\child"sv,
	};

	REQUIRE(std::ranges::equal(Expected, Items));

	REQUIRE(PrepareTreeData(Items, L"C:\\"sv));
	REQUIRE(Items[2].Parent == 1uz);
	REQUIRE(Items[3].Parent == 2uz);
	REQUIRE(Items[5].Parent == 4uz);
	REQUIRE_FALSE(Items[1].Last);
	REQUIRE(Items[4].Last);
	REQUIRE(tree_prefix(Items, 3, 2, TestTreeLineSymbols) == L"|   └─"sv);
	REQUIRE(tree_prefix(Items, 5, 1, TestTreeLineSymbols) == L"  └─"sv);
}

TEST_CASE("tree.sort.ordering")
{
	string_view const Names[]
	{
		L"\\\\server\\share\\"sv,
		L"\\\\server\\share\\dir"sv,
		L"\\\\server\\share\\dir\\child"sv,
		L"\\\\server\\share\\dir.old"sv,
		L"C:\\a1"sv,
		L"C:\\a01"sv,
		L"C:\\A1\\child"sv,
		L"C:\\a2"sv,
	};

	for (const auto Left: Names)
	{
		REQUIRE_FALSE(tree_path_less(Left, Left));

		for (const auto Middle: Names)
		{
			if (!tree_path_less(Left, Middle))
				continue;

			REQUIRE_FALSE(tree_path_less(Middle, Left));

			for (const auto Right: Names)
				if (tree_path_less(Middle, Right))
					REQUIRE(tree_path_less(Left, Right));
		}
	}

	REQUIRE(tree_path_less(Names[0], Names[1]));
	REQUIRE(tree_path_less(Names[1], Names[2]));
	REQUIRE(tree_path_less(Names[2], Names[3]));
	REQUIRE(tree_path_less(L"C:\\a10"sv, L"C:\\a2"sv));
	REQUIRE_FALSE(tree_path_less(L"C:\\ABC"sv, L"c:\\abc"sv));
	REQUIRE_FALSE(tree_path_less(L"c:\\abc"sv, L"C:\\ABC"sv));
}

TEST_CASE("tree.cache.order")
{
	TreeListCache Cache;

	string_view const Items[]
	{
		L"\\Windows.old\\System32"sv,
		L"\\Windows\\System32"sv,
		L"\\Windows.old"sv,
		L"\\Windows"sv,
		L"\\"sv,
		L"\\windows"sv
	};

	for (const auto Name: Items)
		Cache.add(Name);

	string_view const Expected[]
	{
		L"\\"sv,
		L"\\Windows"sv,
		L"\\Windows\\System32"sv,
		L"\\Windows.old"sv,
		L"\\Windows.old\\System32"sv
	};

	REQUIRE(std::ranges::equal(Cache, Expected));

	Cache.remove(L"\\WINDOWS"sv);

	string_view const Remaining[]
	{
		L"\\"sv,
		L"\\Windows.old"sv,
		L"\\Windows.old\\System32"sv
	};

	REQUIRE(std::ranges::equal(Cache, Remaining));

	Cache.add(L"\\Windows"sv);
	Cache.add(L"\\Windows\\System32"sv);

	REQUIRE(std::ranges::equal(Cache, Expected));

	Cache.rename(L"\\Windows"sv, L"\\New\\Location\\Windows"sv);

	string_view const Renamed[]
	{
		L"\\"sv,
		L"\\New"sv,
		L"\\New\\Location"sv,
		L"\\New\\Location\\Windows"sv,
		L"\\New\\Location\\Windows\\System32"sv,
		L"\\Windows.old"sv,
		L"\\Windows.old\\System32"sv,
	};

	REQUIRE(std::ranges::equal(Cache, Renamed));

	Cache.remove(L"\\New\\"sv);
	REQUIRE(std::ranges::equal(Cache, Remaining));

	string_view const WithTrailing[]
	{
		L"\\"sv,
		L"\\New"sv,
		L"\\New\\Child"sv,
		L"\\Windows.old"sv,
		L"\\Windows.old\\System32"sv,
	};

	Cache.add(L"\\New\\Child\\"sv);
	REQUIRE(std::ranges::equal(Cache, WithTrailing));

	string_view const MissingSource[]
	{
		L"\\"sv,
		L"\\New"sv,
		L"\\New\\Child"sv,
		L"\\Other"sv,
		L"\\Other\\Destination"sv,
		L"\\Windows.old"sv,
		L"\\Windows.old\\System32"sv,
	};

	Cache.rename(L"\\Missing"sv, L"\\Other\\Destination"sv);
	REQUIRE(std::ranges::equal(Cache, MissingSource));

	Cache.remove(L"\\"sv);
	REQUIRE(Cache.empty());
}

TEST_CASE("tree.cache.rename")
{
	TreeListCache Cache;

	string_view const CaseRenamed[]
	{
		L"\\"sv,
		L"\\peasant"sv,
		L"\\peasant\\inventory"sv,
		L"\\peasant\\inventory\\chicken"sv,
		L"\\peasant\\inventory\\pitchfork"sv,
		L"\\peasant.old"sv,
		L"\\peasant.old\\inventory"sv,
		L"\\peasant.old\\inventory\\chicken"sv,
	};

	Cache.add(L"\\peasant\\inventory\\pitchfork"sv);
	Cache.add(L"\\peasant\\inventory\\chicken"sv);
	Cache.add(L"\\Peasant.old\\inventory\\chicken"sv);
	Cache.rename(L"\\peasant\\"sv, L"\\PEASANT\\"sv);
	REQUIRE_FALSE(std::ranges::equal(Cache, CaseRenamed));

	Cache.rename(L"\\PEASANT\\"sv, L"\\peasant\\"sv);
	Cache.rename(L"\\Peasant.old\\"sv, L"\\peasant.old\\"sv);
	REQUIRE(std::ranges::equal(Cache, CaseRenamed));

	string_view const Renamed[]
	{
		L"\\"sv,
		L"\\king"sv,
		L"\\king\\inventory"sv,
		L"\\king\\inventory\\excalibur"sv,
		L"\\king\\inventory\\royal_falcon"sv,
		L"\\peasant.old"sv,
		L"\\peasant.old\\inventory"sv,
		L"\\peasant.old\\inventory\\chicken"sv,
	};

	Cache.rename(L"\\peasant\\inventory\\pitchfork"sv, L"\\peasant\\inventory\\excalibur"sv);
	Cache.rename(L"\\peasant"sv, L"\\king"sv);
	Cache.rename(L"\\king\\inventory\\chicken"sv, L"\\king\\inventory\\royal_falcon"sv);
	REQUIRE(std::ranges::equal(Cache, Renamed));
}

TEST_CASE("tree.prepare")
{
	TreeItem const TestTreeItems[]
	{
		{ L"C:\\"s,             0, string::npos, true  },
		{ L"C:\\a"s,            1, string::npos, false },
		{ L"C:\\a\\one"s,       2, 1,            false },
		{ L"C:\\a\\one\\meow"s, 3, 2,            true  },
		{ L"C:\\a\\two"s,       2, 1,            true  },
		{ L"C:\\b"s,            1, string::npos, true  },
		{ L"C:\\b\\only"s,      2, 5,            true  },
	};

	std::vector<TreeItem> Items;

	for (const auto& i: TestTreeItems)
		Items.emplace_back(i.strName);

	REQUIRE(PrepareTreeData(Items, L"C:\\"sv));
	REQUIRE(std::ranges::equal(Items, TestTreeItems));

	const struct
	{
		size_t Index, PrefixCount;
		string_view Result;
	}
	Tests[]
	{
		{ 1, 0, L"├─"sv },
		{ 2, 1, L"| ├─"sv },
		{ 3, 2, L"| | └─"sv },
		{ 3, 1, L"| └─"sv },
		{ 4, 1, L"| └─"sv },
		{ 6, 1, L"  └─"sv },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(tree_prefix(Items, i.Index, i.PrefixCount, TestTreeLineSymbols) == i.Result);
	}

	REQUIRE(PrepareTreeData(Items, L"C:\\"sv));
	REQUIRE_FALSE(Items[1].Last);
	REQUIRE_FALSE(Items[2].Last);
}

TEST_CASE("tree.prepare.deep")
{
	std::vector<TreeItem> Items;
	auto Name = L"C:"s;
	Items.emplace_back(Name + L'\\');
	for (size_t Index = 0; Index != 300; ++Index)
	{
		Name += L"\\a"sv;
		Items.emplace_back(Name);
	}

	REQUIRE(PrepareTreeData(Items, L"C:\\"sv));
	for (size_t Index = 1; Index != Items.size(); ++Index)
	{
		REQUIRE(Items[Index].Depth == Index);
		REQUIRE(Items[Index].Parent == (Index == 1? string::npos : Index - 1));
		REQUIRE(Items[Index].Last);
	}

	REQUIRE(tree_prefix(Items, 300, 299, TestTreeLineSymbols) == string(598, L' ') + L"└─"sv);
	REQUIRE(tree_prefix(Items, 300, 2, TestTreeLineSymbols) == L"    └─"sv);
}

TEST_CASE("tree.prepare.invalid")
{
	TreeItem Items[]
	{
		{ L"C:\\"s },
		{ L"C:"s },
	};

	REQUIRE_FALSE(PrepareTreeData(Items, L"C:\\"sv));
	REQUIRE(!Items[1].Depth);

	Items[1].strName = L"C:/a"sv;
	REQUIRE_FALSE(PrepareTreeData(Items, L"C:\\"sv));
	REQUIRE(!Items[1].Depth);

	Items[1].strName = L"C:\\a\\missing\\child"sv;
	REQUIRE(PrepareTreeData(Items, L"C:\\"sv));
	REQUIRE(tree_prefix(Items, 1, 2, TestTreeLineSymbols) == L"| | └─"sv);
}
#endif
