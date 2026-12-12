-- test_fsf.lua
local asrt = assert(loadfile(far.PluginStartupInfo().ModuleDir.."test\\assert.lua")) ()
local F = far.Flags
local bor = bit64.bor

local function test_Clipboard()
  local orig = far.PasteFromClipboard()
  local values = { nil, "foo", "", n=3 }
  for k=1,values.n do
    local v = values[k]
    far.CopyToClipboard(v)
    asrt.eq(far.PasteFromClipboard(), v)
  end
  if orig then far.CopyToClipboard(orig) end
  asrt.eq(far.PasteFromClipboard(), orig)
end

local function test_ProcessName()
  asrt.istrue  (far.CheckMask("f*.ex?"))
  asrt.istrue  (far.CheckMask("/(abc)?def/"))
  asrt.isfalse (far.CheckMask("/[[[/"))

  asrt.eq    (far.GenerateName("a??b.*", "cdef.txt"),     "adeb.txt")
  asrt.eq    (far.GenerateName("a??b.*", "cdef.txt", 50), "adeb.txt")
  asrt.eq    (far.GenerateName("a??b.*", "cdef.txt", 2),  "adbef.txt")

  asrt.istrue  (far.CmpName("f*.ex?",      "ftp.exe"        ))
  asrt.istrue  (far.CmpName("f*.ex?",      "fc.exe"         ))
  asrt.istrue  (far.CmpName("f*.ex?",      "f.ext"          ))

  asrt.istrue  (far.CmpName("f*.ex?",      "FTP.exe"        ))

  asrt.isfalse (far.CmpName("f*.ex?",      "a/f.ext"        ))
  asrt.isfalse (far.CmpName("f*.ex?",      "a/f.ext", 0     ))
  asrt.istrue  (far.CmpName("f*.ex?",      "a/f.ext", "PN_SKIPPATH" ))

  asrt.istrue  (far.CmpName("*co*",        "color.ini"      ))
  asrt.istrue  (far.CmpName("*co*",        "edit.com"       ))
  asrt.istrue  (far.CmpName("[c-ft]*.txt", "config.txt"     ))
  asrt.istrue  (far.CmpName("[c-ft]*.txt", "demo.txt"       ))
  asrt.istrue  (far.CmpName("[c-ft]*.txt", "faq.txt"        ))
  asrt.istrue  (far.CmpName("[c-ft]*.txt", "tips.txt"       ))
  asrt.istrue  (far.CmpName("*",           "foo.bar"        ))
  asrt.istrue  (far.CmpName("*.cpp",       "foo.cpp"        ))
  asrt.isfalse (far.CmpName("*.cpp",       "foo.abc"        ))
  asrt.isfalse (far.CmpName("*|*.cpp",     "foo.abc"        )) -- exclude mask not supported
  asrt.isfalse (far.CmpName("*,*",         "foo.bar"        )) -- mask list not supported

  asrt.istrue (far.CmpNameList("*",          "foo.bar"    ))
  asrt.istrue (far.CmpNameList("*.cpp",      "foo.cpp"    ))
  asrt.isfalse(far.CmpNameList("*.cpp",      "foo.abc"    ))

  asrt.istrue (far.CmpNameList("*|*.cpp",    "foo.abc"    )) -- exclude mask IS supported
  asrt.istrue (far.CmpNameList("|*.cpp",     "foo.abc"    ))
  asrt.istrue (far.CmpNameList("*|",         "foo.abc"    ))
  asrt.istrue (far.CmpNameList("*|bar|*",    "foo.abc"    ))
  asrt.isfalse(far.CmpNameList("*|*.abc",    "foo.abc"    ))
  asrt.isfalse(far.CmpNameList("|",          "foo.abc"    ))

  asrt.istrue (far.CmpNameList("*.aa,*.bar", "foo.bar"    ))
  asrt.istrue (far.CmpNameList("*.aa,*.bar", "c:/foo.bar" ))
  asrt.istrue (far.CmpNameList("/.+/",       "c:/foo.bar" ))
  asrt.istrue (far.CmpNameList("/bar$/",     "c:/foo.bar" ))
  asrt.isfalse(far.CmpNameList("/dar$/",     "c:/foo.bar" ))
  asrt.istrue (far.CmpNameList("/abcd/;*",    "/abcd/foo.bar", "PN_SKIPPATH"))
  asrt.istrue (far.CmpNameList("/Makefile(.+)?/", "Makefile"))
  asrt.istrue (far.CmpNameList("/makefile([._\\-].+)?$/i", "Makefile", "PN_SKIPPATH"))

  asrt.isfalse (far.CmpNameList("f*.ex?",    "a/f.ext", 0     ))
  asrt.istrue  (far.CmpNameList("f*.ex?",    "a/f.ext", "PN_SKIPPATH" ))

  asrt.istrue  (far.CmpNameList("/ BAR ; /xi  ;*.md", "bar;foo"))
  asrt.isfalse (far.CmpNameList("/ BAR ; /xi  ;*.md", "bar,foo"))
  asrt.istrue  (far.CmpNameList("/ BAR ; /xi  ;*.md", "README.md"))
  asrt.isfalse (far.CmpNameList("/ BAR ; /xi  ;*.md", "README.me"))
end


local function test_path_funcs()
  local dir = asrt.table(panel.GetPanelDirectory(nil,1)).Name
  asrt.eq (far.GetCurrentDirectory(), dir)
  asrt.eq (far.ConvertPath("abcd"), win.JoinPath(dir, "abcd"))
  asrt.eq(far.ConvertPath([[c:\foo\bar\..\..\abc]], "CPM_FULL"), [[c:\abc]])
end


local function test_FormatFileSize()
  -- Language-independent: basic width, alignment, and zero
  asrt.eq(far.FormatFileSize(123456, 0),  "123456")
  asrt.eq(far.FormatFileSize(123456, 8),  "  123456")
  asrt.eq(far.FormatFileSize(123456, -8), "123456  ")
  asrt.eq(far.FormatFileSize(0, 0),       "0")
  asrt.eq(far.FormatFileSize(0, 5),       "    0")
  asrt.eq(far.FormatFileSize(0, -5),      "0    ")

  -- Locale-dependent separators (probed so tests pass under any Windows locale)
  local sep = far.FormatFileSize(1000, 0, F.FFFS_COMMAS):match("^1(.*)000$") or ""
  local dec = far.FormatFileSize(1024, 0, F.FFFS_FLOATSIZE):match("^1(.*)00") or "."

  if win.GetEnv("FARLANG") ~= "English" then return end

  -- FFFS_SHOWBYTESINDEX
  asrt.eq(far.FormatFileSize(0,   0, F.FFFS_SHOWBYTESINDEX), "0 B")
  asrt.eq(far.FormatFileSize(123, 0, F.FFFS_SHOWBYTESINDEX), "123 B")
  asrt.eq(far.FormatFileSize(123, 0, bor(F.FFFS_SHOWBYTESINDEX, F.FFFS_ECONOMIC)), "123B")
  asrt.eq(far.FormatFileSize(123, 0, bor(F.FFFS_SHOWBYTESINDEX, F.FFFS_THOUSAND)), "123 b")
  asrt.eq(far.FormatFileSize(123, 6, F.FFFS_SHOWBYTESINDEX), " 123 B")
  asrt.eq(far.FormatFileSize(123, 6, bor(F.FFFS_SHOWBYTESINDEX, F.FFFS_ECONOMIC)), "  123B")

  -- FFFS_COMMAS
  asrt.eq(far.FormatFileSize(12345678, 0,  F.FFFS_COMMAS), "12"..sep.."345"..sep.."678")
  if #sep == 1 then
    asrt.eq(far.FormatFileSize(12345678, 12, F.FFFS_COMMAS), "  12"..sep.."345"..sep.."678")
    asrt.eq(far.FormatFileSize(12345678, 8,  F.FFFS_COMMAS), "12"..sep.."056 K")
  end
  asrt.eq(far.FormatFileSize(12345678, 7,  F.FFFS_COMMAS), "   12 M")

  -- Automatic width-based scaling
  asrt.eq(far.FormatFileSize(12345678, 7),  "12056 K")
  asrt.eq(far.FormatFileSize(12345678, 6),  "  12 M")
  asrt.eq(far.FormatFileSize(12345678, -6), "12 M  ")
  asrt.eq(far.FormatFileSize(12345678, 6, F.FFFS_ECONOMIC), "12056K")
  asrt.eq(far.FormatFileSize(12345678, 7, F.FFFS_THOUSAND), "12346 k")
  asrt.eq(far.FormatFileSize(12345678, 6, F.FFFS_THOUSAND), "  12 m")

  -- FFFS_FLOATSIZE
  asrt.eq(far.FormatFileSize(0,        0, F.FFFS_FLOATSIZE), "0")
  asrt.eq(far.FormatFileSize(999,      0, F.FFFS_FLOATSIZE), "999")
  asrt.eq(far.FormatFileSize(999,      0, bor(F.FFFS_FLOATSIZE, F.FFFS_SHOWBYTESINDEX)), "999 B")
  asrt.eq(far.FormatFileSize(1000,     0, F.FFFS_FLOATSIZE), "1000")
  asrt.eq(far.FormatFileSize(1023,     0, F.FFFS_FLOATSIZE), "1023")
  asrt.eq(far.FormatFileSize(1000,     0, bor(F.FFFS_FLOATSIZE, F.FFFS_THOUSAND)), "1"..dec.."00 k")
  asrt.eq(far.FormatFileSize(1024,     0, F.FFFS_FLOATSIZE), "1"..dec.."00 K")
  asrt.eq(far.FormatFileSize(1024,     0, bor(F.FFFS_FLOATSIZE, F.FFFS_ECONOMIC)), "1"..dec.."00K")
  asrt.eq(far.FormatFileSize(1024,     8, F.FFFS_FLOATSIZE), "  1"..dec.."00 K")
  asrt.eq(far.FormatFileSize(1024,     8, bor(F.FFFS_FLOATSIZE, F.FFFS_ECONOMIC)), "   1"..dec.."00K")
  asrt.eq(far.FormatFileSize(12345678, 0, F.FFFS_FLOATSIZE), "11"..dec.."8 M")
  asrt.eq(far.FormatFileSize(12345678, 0, bor(F.FFFS_FLOATSIZE, F.FFFS_ECONOMIC)), "11"..dec.."8M")
  asrt.eq(far.FormatFileSize(12340000, 0, bor(F.FFFS_FLOATSIZE, F.FFFS_THOUSAND)), "12"..dec.."3 m")
  asrt.eq(far.FormatFileSize(12340000, 0, bor(F.FFFS_FLOATSIZE, F.FFFS_THOUSAND, F.FFFS_ECONOMIC)), "12"..dec.."3m")

  -- FFFS_MINSIZEINDEX (0=K .. 5=E; Far 3 never scales down to 0)
  asrt.eq(far.FormatFileSize(0,        0, F.FFFS_MINSIZEINDEX, 0), "0")
  asrt.eq(far.FormatFileSize(511,      0, F.FFFS_MINSIZEINDEX, 0), "511")
  asrt.eq(far.FormatFileSize(512,      0, F.FFFS_MINSIZEINDEX, 0), "1 K")
  asrt.eq(far.FormatFileSize(600,      0, F.FFFS_MINSIZEINDEX, 0), "1 K")
  asrt.eq(far.FormatFileSize(600,      0, bor(F.FFFS_MINSIZEINDEX, F.FFFS_ECONOMIC), 0), "1K")
  asrt.eq(far.FormatFileSize(1535,     0, F.FFFS_MINSIZEINDEX, 0), "1 K")
  asrt.eq(far.FormatFileSize(1536,     0, F.FFFS_MINSIZEINDEX, 0), "2 K")
  asrt.eq(far.FormatFileSize(12345678, 0, F.FFFS_MINSIZEINDEX, 0), "12056 K")
  asrt.eq(far.FormatFileSize(12345678, 0, F.FFFS_MINSIZEINDEX, 1), "12 M")
  asrt.eq(far.FormatFileSize(12345678, 0, F.FFFS_MINSIZEINDEX, 2), "12 M")
  asrt.eq(far.FormatFileSize(12345678, 0, F.FFFS_MINSIZEINDEX, 3), "12 M")
  asrt.eq(far.FormatFileSize(12345678, 8, F.FFFS_MINSIZEINDEX, 1), "    12 M")
  asrt.eq(far.FormatFileSize(12345678, 0, bor(F.FFFS_MINSIZEINDEX, F.FFFS_COMMAS), 0), "12"..sep.."056 K")
  asrt.eq(far.FormatFileSize(12345678, 0, bor(F.FFFS_MINSIZEINDEX, F.FFFS_ECONOMIC), 1), "12M")
  asrt.eq(far.FormatFileSize(12345678, 0, bor(F.FFFS_MINSIZEINDEX, F.FFFS_THOUSAND), 0), "12346 k")

  -- Arg 4 is authoritative for MinSizeIndex (omitting it clears low mask bits from arg 3)
  asrt.eq(far.FormatFileSize(12345678, 0, bor(F.FFFS_MINSIZEINDEX, 1)),    "12056 K")
  asrt.eq(far.FormatFileSize(12345678, 0, bor(F.FFFS_MINSIZEINDEX, 1), 1), "12 M")

  -- Forced P (4), E (5), and out-of-range index clamping (6)
  asrt.eq(far.FormatFileSize(1024^5, 0, F.FFFS_MINSIZEINDEX, 4), "1 P")
  asrt.eq(far.FormatFileSize(1024^5, 0, F.FFFS_MINSIZEINDEX, 5), "1 P")
  asrt.eq(far.FormatFileSize(1024^6, 0, F.FFFS_MINSIZEINDEX, 5), "1 E")
  asrt.eq(far.FormatFileSize(1024^6, 0, F.FFFS_MINSIZEINDEX, 6), "1 E")

  -- Large 64-bit sizes (automatic/float scaling)
  asrt.eq(far.FormatFileSize(1024^5, 0, F.FFFS_FLOATSIZE), "1"..dec.."00 P")
  asrt.eq(far.FormatFileSize(1024^6, 0, F.FFFS_FLOATSIZE), "1"..dec.."00 E")
  asrt.eq(far.FormatFileSize(1000^5, 0, bor(F.FFFS_FLOATSIZE, F.FFFS_THOUSAND)), "1"..dec.."00 p")
  asrt.eq(far.FormatFileSize(1024^6, 5), "  1 E")

  -- String/table flag forms supported by LuaFAR's OptFlags
  asrt.eq(far.FormatFileSize(12345678, 0, { FFFS_MINSIZEINDEX=1, FFFS_ECONOMIC=1 }, 1), "12M")
  asrt.eq(far.FormatFileSize(123, 0, "FFFS_SHOWBYTESINDEX"), "123 B")
  
  -- my old tests
  asrt.eq(far.FormatFileSize(123456, 0), "123456")
  asrt.eq(far.FormatFileSize(123456, 8), "  123456")
  asrt.eq(far.FormatFileSize(123456, -8), "123456  ")
  asrt.eq(far.FormatFileSize(123456, 0, F.FFFS_COMMAS), "123,456")
  asrt.eq(far.FormatFileSize(123456, 0, F.FFFS_SHOWBYTESINDEX), "123456 B")
  asrt.eq(far.FormatFileSize(123456, 0, F.FFFS_FLOATSIZE), "121 K")
  asrt.eq(far.FormatFileSize(123456, 0, F.FFFS_FLOATSIZE+F.FFFS_ECONOMIC), "121K")
  asrt.eq(far.FormatFileSize(123456, 0, F.FFFS_FLOATSIZE+F.FFFS_THOUSAND), "123 k")
  asrt.eq(far.FormatFileSize(2^42+2^34, 0, F.FFFS_SHOWBYTESINDEX+F.FFFS_MINSIZEINDEX, 0x3), "4 T")
  asrt.eq(far.FormatFileSize(2^42+2^34, 0, F.FFFS_SHOWBYTESINDEX+F.FFFS_MINSIZEINDEX, 0x2), "4112 G")
  asrt.eq(far.FormatFileSize(2^42+2^34, 0, F.FFFS_SHOWBYTESINDEX+F.FFFS_MINSIZEINDEX, 0x1), "4210688 M")
  asrt.eq(far.FormatFileSize(2^42+2^34, 0, F.FFFS_SHOWBYTESINDEX+F.FFFS_MINSIZEINDEX, 0x0), "4311744512 K")
end


local function test_text_funcs()
  asrt.istrue  (far.LIsAlpha("A"))
  asrt.istrue  (far.LIsAlpha("Я"))
  asrt.isfalse (far.LIsAlpha("7"))
  asrt.isfalse (far.LIsAlpha(";"))

  asrt.istrue  (far.LIsAlphanum("A"))
  asrt.istrue  (far.LIsAlphanum("Я"))
  asrt.istrue  (far.LIsAlphanum("7"))
  asrt.isfalse (far.LIsAlphanum(";"))

  asrt.isfalse (far.LIsLower("A"))
  asrt.istrue  (far.LIsLower("a"))
  asrt.isfalse (far.LIsLower("Я"))
  asrt.istrue  (far.LIsLower("я"))
  asrt.isfalse (far.LIsLower("7"))
  asrt.isfalse (far.LIsLower(";"))

  asrt.istrue  (far.LIsUpper("A"))
  asrt.isfalse (far.LIsUpper("a"))
  asrt.istrue  (far.LIsUpper("Я"))
  asrt.isfalse (far.LIsUpper("я"))
  asrt.isfalse (far.LIsUpper("7"))
  asrt.isfalse (far.LIsUpper(";"))

  asrt.eq (far.LLowerBuf("abc-ABC-эюя-ЭЮЯ-7;"), "abc-abc-эюя-эюя-7;")
  asrt.eq (far.LUpperBuf("abc-ABC-эюя-ЭЮЯ-7;"), "ABC-ABC-ЭЮЯ-ЭЮЯ-7;")

  asrt.lt (far.LStricmp("abc", "def") , 0)
  asrt.gt (far.LStricmp("def", "abc") , 0)
  asrt.eq (far.LStricmp("abc", "abc") , 0)
  asrt.lt (far.LStricmp("ABC", "def") , 0)
  asrt.gt (far.LStricmp("DEF", "abc") , 0)
  asrt.eq (far.LStricmp("ABC", "abc") , 0)

  asrt.lt (far.LStrnicmp("abc", "def", 3), 0)
  asrt.gt (far.LStrnicmp("def", "abc", 3), 0)
  asrt.eq (far.LStrnicmp("abc", "abc", 3), 0)
  asrt.lt (far.LStrnicmp("ABC", "def", 3), 0)
  asrt.gt (far.LStrnicmp("DEF", "abc", 3), 0)
  asrt.eq (far.LStrnicmp("ABC", "abc", 3), 0)
  asrt.eq (far.LStrnicmp("111abc", "111def", 3), 0)
  asrt.lt (far.LStrnicmp("111abc", "111def", 4), 0)

  asrt.eq(far.GetPathRoot[[D:\foo\bar]], [[D:\]])
end


local function test_far_FarClock()
  -- check time difference
  local temp = far.FarClock()
  win.Sleep(500)
  temp = (far.FarClock() - temp) / 1000
  assert(temp > 480 and temp < 550, temp)
  -- check granularity
  local OK = false
  temp = far.FarClock() % 10
  for _ = 1,10 do
    win.Sleep(20)
    if temp ~= far.FarClock() % 10 then OK=true; break; end
  end
  asrt.istrue(OK)
end


local function test_all()
  test_Clipboard()
  test_path_funcs()
  test_ProcessName()
  test_text_funcs()
  test_FormatFileSize()
  test_far_FarClock()
end


return {
  test_all = test_all;
}
