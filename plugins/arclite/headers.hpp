#pragma once

#include <compiler.hpp>

#include <algorithm>
#include <chrono>
#include <functional>
#include <iomanip>
#include <iterator>
#include <limits>
#include <list>
#include <numeric>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <sstream>
#include <stack>
#include <string>
#include <string_view>
#include <vector>

#include <cassert>
#include <cmath>
#include <cstring>
#include <ctime>

#include <windows.h>
#include <shobjidl.h>
#include <winioctl.h>

#include <process.h>

WARNING_PUSH()
WARNING_DISABLE_MSC(5204) // 'type-name': class has virtual functions, but its trivial destructor is not virtual; instances of objects derived from this class may not be destructed correctly
WARNING_DISABLE_GCC("-Wsuggest-override")
WARNING_DISABLE_CLANG("-Weverything")

#include <basetyps.h>

#include "7z/h/CPP/7zip/Archive/IArchive.h"
#include "7z/h/CPP/7zip/IPassword.h"
#include "7z/h/CPP/7zip/ICoder.h"

WARNING_POP()

#include <plugin.hpp>
#include <farcolor.hpp>

using string = std::wstring;
using string_view = std::wstring_view;
using size_t = std::size_t;

inline namespace literals
{
	using namespace std::literals;
}
