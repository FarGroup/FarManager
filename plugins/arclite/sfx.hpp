#pragma once

struct SfxOptions;

void create_sfx_module(const std::wstring& file_path, const SfxOptions& sfx_options);
void attach_sfx_module(std::wstring_view file_path, const SfxOptions& sfx_options);
