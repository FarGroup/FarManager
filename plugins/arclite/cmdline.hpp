#pragma once

#define E_BAD_FORMAT MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x201)

enum CommandType
{
	cmdOpen,
	cmdCreate,
	cmdUpdate,
	cmdExtract,
	cmdTest,
	cmdExtractItems,
	cmdDeleteItems
};

struct CommandArgs
{
	CommandType cmd;
	std::vector<string> args;
};

CommandArgs parse_command(string_view cmd_text);
CommandArgs parse_plugin_call(const OpenMacroInfo* omi);

std::list<string> parse_listfile(string_view str);

struct OpenCommand
{
	OpenOptions options;
};

OpenCommand parse_open_command(const CommandArgs& ca);

struct UpdateCommand
{
	bool new_arc;
	bool level_defined;
	bool method_defined;
	bool solid_defined;
	bool encrypt_defined;
	UpdateOptions options;
	std::vector<string> files;
	std::vector<string> listfiles;
};

UpdateCommand parse_update_command(const CommandArgs& ca);

struct ExtractCommand
{
	ExtractOptions options;
	std::vector<string> arc_list;
};

ExtractCommand parse_extract_command(const CommandArgs& ca);

struct ExtractItemsCommand
{
	ExtractOptions options;
	string archname;
	std::vector<string> items;
};

ExtractItemsCommand parse_extractitems_command(const CommandArgs& ca);

struct TestCommand
{
	std::vector<string> arc_list;
};

TestCommand parse_test_command(const CommandArgs& ca);
