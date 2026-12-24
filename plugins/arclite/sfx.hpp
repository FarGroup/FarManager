#pragma once

struct SfxOptions;

void create_sfx_module(const string& file_path, const SfxOptions& sfx_options);
void attach_sfx_module(string_view file_path, const SfxOptions& sfx_options);
