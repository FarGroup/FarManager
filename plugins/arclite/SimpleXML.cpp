#include "SimpleXML.hpp"

#include <string_utils.hpp>

namespace SimpleXML
{
#ifdef _DEBUG
	static const wchar_t* texts[]
	{
		L"ok",
		L"bad argument(s)",
		L"unexpected end of data",
		L"unexpected symbol",
		L"tag end mismatch",
		L"depth overflow",
		L"= missed",
		L"' or \" missed",
	};

	static const wchar_t* err_text(parseRet ret)
	{
		static_assert(static_cast<size_t>(parseRet::COUNT) == std::size(texts), "parseRet mismatch");
		return texts[static_cast<size_t>(ret)];
	}
#endif

	static const auto
		bom_utf8 = "\xEF\xBB\xBF"sv,
		xml_header = "<?xml "sv,
		comment_begin = "<!--"sv,
		cdata_begin = "<![CDATA["sv,
		doctype_begin = "<!DOCTYPE"sv;

	class ParseException
	{
	public:
		parseRet   ret;
		const char* ps;
		explicit ParseException(parseRet _Ret, const char* _Pos): ret(_Ret), ps(_Pos) {}
	};

	class Cursor
	{
	public:
		Cursor(const char* _Beg, const char* _End) noexcept: ps(_Beg), pe(_End), saved_start(_Beg) {}

		void save_start() noexcept { saved_start = ps; }
		std::string_view get_saved(const int offset = 0) const noexcept { return { saved_start, static_cast<size_t>(ps + offset - saved_start) }; }
		const char* data() const noexcept { return ps; }
		void move(const int offset) noexcept { ps += offset; }

		static bool space(const char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\0'; }
		static bool Name(const char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
		static bool name(const char c) noexcept { return Name(c) || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == ':'; }

		char skip_spaces() noexcept
		{
			while (ps < pe && space(*ps)) ++ps;
			return ps < pe? *ps : '\0';
		}

		void check_end() const { if (ps >= pe) throw ParseException(parseRet::UnexpectedEnd, ps); }

		char look_next() const noexcept { return ps < pe? *ps : '\0'; }
		char get_next() { check_end(); return *ps++; }
		void ensure_next(const char c) { if (c != get_next()) throw ParseException(parseRet::UnexpectedChr, --ps); }
		void ensure_next(const std::string_view v) { for (const char c: v) ensure_next(c); }

		bool is_next(const std::string_view v, int offset = 0) const noexcept
		{
			const char* pb = ps + offset;
			return std::string_view(pb, static_cast<size_t>(pe - pb)).starts_with(v);
		}

		char skip_name()
		{
			if (!Name(get_next()))
				throw ParseException(parseRet::UnexpectedChr, --ps);
			while (ps < pe && name(*ps)) ++ps;
			check_end();
			return *ps;
		}

		char find_tag_end()
		{
			char q = '\0';
			while (ps < pe && *ps != '<' && (q || *ps != '>'))
			{
				if (q) { if (q == *ps) q = '\0'; }
				else { if (*ps == '"' || *ps == '\'') q = *ps; }
				++ps;
			}
			check_end();
			if (*ps != '>')
				throw ParseException(parseRet::UnexpectedChr, ps); else { ++ps; return ps[-2]; }
		}

	private:
		const char* ps;
		const char* pe;
		const char* saved_start;
	};

	parseRet parse(const char* xml, size_t size, const IParseCallback* cb)
	{
		std::string_view tags[32]{};
		std::string_view body[std::size(tags)]{};

		const auto topmost = static_cast<int>(std::size(tags) - 1);
		int top = 0 - 1;

		auto res = parseRet::Ok;

#ifndef _DEBUG
		[[maybe_unused]]
#endif
		bool attr = false;

		try
		{
			if (!xml || !size || !cb)
				throw ParseException(parseRet::BadArgs, xml);

			Cursor s(xml, xml + size);
			if (s.look_next() == bom_utf8.data()[0]) // [BOM]<?xml ... ?>
				s.ensure_next(bom_utf8);
			s.ensure_next(xml_header);
			if (s.find_tag_end() != '?')
				throw ParseException(parseRet::UnexpectedChr, s.data() - 2);

			for (;;)
			{
				if (s.get_next() != '<')
					continue;

				auto c = s.get_next();

				if (c == '!')
				{
					if (s.is_next(comment_begin, -2)) // <!--...-->
						c = '-';
					else if (s.is_next(cdata_begin, -2)) //  <![CDATA[...]]>
						c = ']';
					else if (s.is_next(doctype_begin, -2))
					{ // <!DOCTYPE ... > or \n]]>
						do { c = s.get_next(); }
						while (c != '>' && c != '\n' && c != '\r');
						if (c != '>')
						{
							for (;;)
							{
								do { c = s.get_next(); }
								while (c == '\n' || c == '\r');
								if (c == ']' && s.look_next() == '>')
								{
									s.move(+1); break;
								}
							}
						}
						continue;
					}
					else
						throw ParseException(parseRet::UnexpectedChr, s.data());

					s.move(static_cast<int>(c == '-'? comment_begin.size() : cdata_begin.size()) - 2);

					for (;;)
					{
						while (s.get_next() != c) {}
						if (s.look_next() != c)
							continue;

						s.move(+1);
						if (s.look_next() != '>')
							continue;

						s.move(+1);
						break;
					}
					continue;
				}

				if (c == '?')
				{ // <? ... ?>
					if (s.find_tag_end() != '?')
						throw ParseException(parseRet::UnexpectedChr, s.data() - 2);
					continue;
				}

				if (c == '/')
				{ // </Tag>
					if (top < 0)
						throw ParseException(parseRet::BadEndTag, s.data() - 2);
					s.save_start();
					body[top] = std::string_view(body[top].data(), static_cast<size_t>(s.data() - 2 - body[top].data()));
					auto t = s.skip_name();
					if (t != '>')
						throw ParseException(parseRet::UnexpectedChr, s.data());
					if (tags[top] != s.get_saved())
						throw ParseException(parseRet::BadEndTag, s.data() - 2 - tags[top].size());
					auto r = cb->OnBody(top, tags, body[top]);
					--top;
					if (r == cbRet::Stop || top < 0)
						break;
					s.move(+1);
					continue;
				}

				if (!s.Name(c))
				{
					throw ParseException(parseRet::UnexpectedChr, s.data() - 1);
				}

				else
				{ // <Tag> <Tag/> <Tag ...> <Tag .../>
					s.move(-1);
					if (top >= topmost)
						throw ParseException(parseRet::DepthOvflow, s.data());
					s.save_start();
					auto t = s.skip_name();
					tags[++top] = s.get_saved();
					s.save_start();
					s.move(+1);
					bool has_attr = false, simple_tag = false;
					if (t != '>')
					{
						if (t == '/')
						{
							s.ensure_next('>');
							simple_tag = true;
						}
						else if (s.space(t))
						{
							has_attr = true;
							simple_tag = s.find_tag_end() == '/';
						}
						else
							throw ParseException(parseRet::UnexpectedChr, s.data() - 1);
					}
					body[top] = std::string_view(s.data(), 0);

					auto all_attributes = s.get_saved(simple_tag? -2 : -1);
					auto r = cb->OnTag(top, tags, all_attributes);
					if (has_attr && r != cbRet::Stop && r != cbRet::ContinueSkipAttr)
					{
						Cursor a(all_attributes.data(), all_attributes.data() + all_attributes.size());
						attr = true;

						while (a.skip_spaces())
						{
							a.save_start();
							auto n = a.skip_name();
							auto attr_name = a.get_saved();

							n = a.skip_spaces();
							if (n != '=')
								throw ParseException(parseRet::EqualMissed, a.data());

							a.move(+1);
							n = a.skip_spaces();
							if (n != '"' && n != '\'')
								throw ParseException(parseRet::QuoteMissed, a.data());

							a.move(+1);
							a.save_start();
							while (a.get_next() != n) {}
							auto attr_value = a.get_saved(-1);

							r = cb->OnAttr(top, tags, attr_name, attr_value);
							if (r == cbRet::Stop || r == cbRet::ContinueSkipAttr)
								break;
						}

						attr = false;
					}
					if (r == cbRet::Stop)
						break;
					if (simple_tag)
					{
						r = cb->OnBody(top, tags, body[top]);
						--top;
						if (r == cbRet::Stop)
							break;
					}
				}
			}
		}

		catch (const ParseException& ex)
		{
#ifdef _DEBUG
			wchar_t out[256];

			wsprintf(
				out,
				L"SimpleXML parser%s failed: off=%d err=%s\n",
				attr? L"(attr)" : L"",
				ex.ps == xml? 0 : static_cast<int>(ex.ps - xml),
				err_text(ex.ret)
			);

			OutputDebugString(out);
#endif
			res = ex.ret;
		}

		return res;
	}
}

// TODO: proper testing framework
#ifdef _DEBUG

#include <iostream>

[[maybe_unused]]
static const struct self_test
{
	self_test()
	{
		using namespace SimpleXML;

		struct Callback: IParseCallback
		{
			std::string prefix(int top, const std::string_view* path) const
			{
				std::string result;
				for (int i = 0; i <= top; ++i)
					result += "/"sv + path[i];
				return result;
			}

			cbRet OnTag(int top, const std::string_view* path, const std::string_view attr) const override
			{
				events.push_back("tag "sv + prefix(top, path) + " ["sv + attr + "]"sv);
				return tag_result;
			}

			cbRet OnBody(int top, const std::string_view* path, const std::string_view body) const override
			{
				events.push_back("body "sv + prefix(top, path) + " ["sv + body + "]"sv);
				return body_result;
			}

			cbRet OnAttr(int top, const std::string_view* path, const std::string_view name, const std::string_view value) const override
			{
				events.push_back("attr "sv + prefix(top, path) + " ["sv + name + "]=["sv + value + "]"sv);
				return attr_result;
			}

			cbRet tag_result = cbRet::Continue;
			cbRet attr_result = cbRet::Continue;
			cbRet body_result = cbRet::Continue;
			mutable std::vector<std::string> events;
		};

		const auto check = [](const bool value, const std::string_view label)
		{
			if (!value)
			{
				std::cerr << "FAIL: "sv << label << '\n';
				DebugBreak();
			}
		};

		const auto run = [](std::string_view xml, const Callback& cb)
		{
			cb.events.clear();
			return parse(xml.data(), xml.size(), &cb);
		};

		Callback cb;

		check(run("<?xml version='1.0'?><root a='x' b=\"\"><child/>text<z k = 'v > w' />tail</root>"sv, cb) == parseRet::Ok, "nested parse"sv);
		check(
			cb.events == std::vector
			{
				"tag /root [ a='x' b=\"\"]"s,
				"attr /root [a]=[x]"s,
				"attr /root [b]=[]"s,
				"tag /root/child []"s,
				"body /root/child []"s,
				"tag /root/z [ k = 'v > w' ]"s,
				"attr /root/z [k]=[v > w]"s,
				"body /root/z []"s,
				"body /root [<child/>text<z k = 'v > w' />tail]"s,
			},
			"callback ranges and order"sv
		);

		check(run("\xEF\xBB\xBF<?xml ?><a><!--x--><![CDATA[y]]><?foo?><!DOCTYPE x><b></b></a>"sv, cb) == parseRet::Ok, "markup parse"sv);
		check(
			cb.events == std::vector
			{
				"tag /a []"s,
				"tag /a/b []"s,
				"body /a/b []"s,
				"body /a [<!--x--><![CDATA[y]]><?foo?><!DOCTYPE x><b></b>]"s,
			},
			"markup body ranges"sv
		);

		check(run("<?xml ?><a></b>"sv, cb) == parseRet::BadEndTag, "mismatched tag"sv);
		check(run("<?xml ?><a x >"sv, cb) == parseRet::EqualMissed, "missing equals"sv);
		check(run("<?xml ?><a x=y>"sv, cb) == parseRet::QuoteMissed, "missing quote"sv);
		check(run("<?xml ?><a x='y>"sv, cb) == parseRet::UnexpectedEnd, "unterminated quote"sv);
		check(run("<?xml ?><a><!"sv, cb) == parseRet::UnexpectedChr, "truncated markup prefix"sv);
		check(run("<?xml ?><a"sv, cb) == parseRet::UnexpectedEnd, "truncated tag"sv);

		check(parse(nullptr, 1, &cb) == parseRet::BadArgs, "null input"sv);
		check(parse("", 0, &cb) == parseRet::BadArgs, "empty input"sv);
		check(parse("x", 1, nullptr) == parseRet::BadArgs, "null callback"sv);

		Callback skip;
		skip.tag_result = cbRet::ContinueSkipAttr;
		check(run("<?xml ?><a bad></a>"sv, skip) == parseRet::Ok, "skip attributes"sv);
		check(
			skip.events == std::vector
			{
				"tag /a [ bad]"s,
				"body /a []"s
			},
			"skip attribute events"sv);

		Callback stop;
		stop.attr_result = cbRet::Stop;
		check(run("<?xml ?><a x='1' y='2'>"sv, stop) == parseRet::Ok, "stop in attribute"sv);
		check(
			stop.events == std::vector
			{
				"tag /a [ x='1' y='2']"s,
				"attr /a [x]=[1]"s
			},
			"stop attribute events"sv
		);

		Callback skip_remaining;
		skip_remaining.attr_result = cbRet::ContinueSkipAttr;
		check(run("<?xml ?><a x='1' y='2'/>"sv, skip_remaining) == parseRet::UnexpectedEnd, "skip remaining attributes"sv);
		check(skip_remaining.events == std::vector
			{
				"tag /a [ x='1' y='2']"s,
				"attr /a [x]=[1]"s,
				"body /a []"s
			},
			"skip remaining attribute events"sv
		);

		std::string deep{ "<?xml ?>"sv };
		for (int i = 0; i != 33; ++i) deep += "<a>";
		check(run(deep, cb) == parseRet::DepthOvflow, "depth limit"sv);

		OutputDebugStringA("All SimpleXML checks passed\n");
	}
}
test;

#endif
