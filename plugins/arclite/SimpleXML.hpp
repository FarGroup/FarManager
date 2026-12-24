#ifndef H_SimpleXML_H
#define H_SimpleXML_H

namespace SimpleXML
{
	enum class cbRet
	{
		Stop,
		Continue,
		ContinueSkipAttr
	};

	class IParseCallback
	{
	public:
		virtual ~IParseCallback() {}
		virtual cbRet OnTag(int top, const std::string_view* path, std::string_view attr) const = 0;
		virtual cbRet OnBody(int top, const std::string_view* path, std::string_view body) const = 0;
		virtual cbRet OnAttr(int top, const std::string_view* path, std::string_view name, std::string_view val) const = 0;
	};

	enum class parseRet
	{
		Ok,
		BadArgs,       // bad argument(s)
		UnexpectedEnd, // unexpected end of data
		UnexpectedChr, // unexpected symbol
		BadEndTag,     // tag end mismatch
		DepthOvflow,   // depth overflow
		EqualMissed,   // = missed
		QuoteMissed,   // ' or " missed
		COUNT
	};

	// !Note: ---------------------------------------------------------------------
	// 1) Multibyte only! (supposed UTF8 decoding in callback)
	// 2) &Entity; should be decoded in callback -- can be found in attribute value
	// 3) <![CDATA[should be decoded in callback]]> -- can be found inside body
	// 4) <?any content skipped ?>
	// 5) <!-- comment also skipped silently -->
	// 6) <!DOCTYPE IGNORED ... > ... ]]>
	//-----------------------------------------------------------------------------
	parseRet parse(const char* xml, size_t size, const IParseCallback* cb);
}
#endif //H_SimpleXML_H
