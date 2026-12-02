#pragma once
// Minimal JSON for the mvm-hlae native API (mirv.mvmCall). Header-only, no dependencies.
// Parse: Mvm::Json::Parse(text, value, &error). Write: value.Dump().

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Mvm {

class Json {
public:
	enum class Type { Null, Bool, Number, String, Array, Object };

	Json() = default;
	Json(bool v) : m_Type(Type::Bool), m_Bool(v) {}
	Json(double v) : m_Type(Type::Number), m_Number(v) {}
	Json(int v) : m_Type(Type::Number), m_Number(v) {}
	Json(const char* v) : m_Type(Type::String), m_String(v ? v : "") {}
	Json(const std::string& v) : m_Type(Type::String), m_String(v) {}

	static Json Array() { Json j; j.m_Type = Type::Array; return j; }
	static Json Object() { Json j; j.m_Type = Type::Object; return j; }

	Type GetType() const { return m_Type; }
	bool IsNull() const { return m_Type == Type::Null; }
	bool IsBool() const { return m_Type == Type::Bool; }
	bool IsNumber() const { return m_Type == Type::Number; }
	bool IsString() const { return m_Type == Type::String; }
	bool IsArray() const { return m_Type == Type::Array; }
	bool IsObject() const { return m_Type == Type::Object; }

	bool AsBool(bool def = false) const { return m_Type == Type::Bool ? m_Bool : (m_Type == Type::Number ? m_Number != 0 : def); }
	double AsNumber(double def = 0.0) const { return m_Type == Type::Number ? m_Number : (m_Type == Type::Bool ? (m_Bool ? 1.0 : 0.0) : def); }
	const std::string& AsString() const { return m_String; }

	// Arrays
	size_t Size() const { return m_Type == Type::Array ? m_Array.size() : (m_Type == Type::Object ? m_Object.size() : 0); }
	const Json& operator[](size_t i) const { return i < m_Array.size() ? m_Array[i] : Null(); }
	void Push(const Json& v) { if (m_Type != Type::Array) { *this = Array(); } m_Array.push_back(v); }
	const std::vector<Json>& Items() const { return m_Array; }

	// Objects
	bool Has(const std::string& key) const { return m_Type == Type::Object && m_Object.count(key) != 0; }
	const Json& Get(const std::string& key) const {
		if (m_Type != Type::Object) return Null();
		auto it = m_Object.find(key);
		return it == m_Object.end() ? Null() : it->second;
	}
	double Num(const std::string& key, double def) const { const Json& j = Get(key); return j.IsNumber() ? j.m_Number : def; }
	bool Bool(const std::string& key, bool def) const { const Json& j = Get(key); return j.IsBool() || j.IsNumber() ? j.AsBool() : def; }
	std::string Str(const std::string& key, const std::string& def = "") const { const Json& j = Get(key); return j.IsString() ? j.m_String : def; }
	Json& Set(const std::string& key, const Json& v) { if (m_Type != Type::Object) { *this = Object(); } m_Object[key] = v; return *this; }
	const std::map<std::string, Json>& Members() const { return m_Object; }

	std::string Dump() const { std::string out; DumpTo(out); return out; }

	static bool Parse(const std::string& text, Json& out, std::string* error = nullptr) {
		Parser p{text.c_str(), text.c_str() + text.size(), {}};
		p.SkipWs();
		if (p.cur == p.end) { out = Json(); return true; } // empty = null
		if (!p.ParseValue(out, 0)) { if (error) *error = p.error; return false; }
		p.SkipWs();
		if (p.cur != p.end) { if (error) *error = "trailing characters"; return false; }
		return true;
	}

	static const Json& Null() { static const Json n; return n; }

private:
	Type m_Type = Type::Null;
	bool m_Bool = false;
	double m_Number = 0.0;
	std::string m_String;
	std::vector<Json> m_Array;
	std::map<std::string, Json> m_Object;

	static void Escape(const std::string& s, std::string& out) {
		out.push_back('"');
		for (unsigned char c : s) {
			switch (c) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (c < 0x20) { char buf[8]; snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
				else out.push_back((char)c);
			}
		}
		out.push_back('"');
	}

	void DumpTo(std::string& out) const {
		switch (m_Type) {
		case Type::Null: out += "null"; break;
		case Type::Bool: out += m_Bool ? "true" : "false"; break;
		case Type::Number: {
			if (!std::isfinite(m_Number)) { out += "null"; break; }
			// to_chars: shortest round-trip form, independent of the process locale
			char buf[64];
			auto res = std::to_chars(buf, buf + sizeof(buf), m_Number);
			out.append(buf, res.ptr);
			break;
		}
		case Type::String: Escape(m_String, out); break;
		case Type::Array: {
			out.push_back('[');
			for (size_t i = 0; i < m_Array.size(); ++i) { if (i) out.push_back(','); m_Array[i].DumpTo(out); }
			out.push_back(']');
			break;
		}
		case Type::Object: {
			out.push_back('{');
			bool first = true;
			for (const auto& kv : m_Object) {
				if (!first) out.push_back(',');
				first = false;
				Escape(kv.first, out);
				out.push_back(':');
				kv.second.DumpTo(out);
			}
			out.push_back('}');
			break;
		}
		}
	}

	struct Parser {
		const char* cur;
		const char* end;
		std::string error;

		void SkipWs() { while (cur < end && (*cur == ' ' || *cur == '\t' || *cur == '\n' || *cur == '\r')) ++cur; }
		bool Fail(const char* msg) { error = msg; return false; }

		bool Literal(const char* lit) {
			const char* p = cur;
			for (; *lit; ++lit, ++p) if (p >= end || *p != *lit) return false;
			cur = p;
			return true;
		}

		static void AppendUtf8(std::string& s, unsigned cp) {
			if (cp < 0x80) s.push_back((char)cp);
			else if (cp < 0x800) { s.push_back((char)(0xC0 | (cp >> 6))); s.push_back((char)(0x80 | (cp & 0x3F))); }
			else if (cp < 0x10000) { s.push_back((char)(0xE0 | (cp >> 12))); s.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); s.push_back((char)(0x80 | (cp & 0x3F))); }
			else { s.push_back((char)(0xF0 | (cp >> 18))); s.push_back((char)(0x80 | ((cp >> 12) & 0x3F))); s.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); s.push_back((char)(0x80 | (cp & 0x3F))); }
		}

		bool Hex4(unsigned& v) {
			if (end - cur < 4) return false;
			v = 0;
			for (int i = 0; i < 4; ++i) {
				char c = *cur++;
				v <<= 4;
				if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
				else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
				else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
				else return false;
			}
			return true;
		}

		bool ParseString(std::string& s) {
			if (cur >= end || *cur != '"') return Fail("expected string");
			++cur;
			while (cur < end) {
				char c = *cur++;
				if (c == '"') return true;
				if (c != '\\') { s.push_back(c); continue; }
				if (cur >= end) break;
				char e = *cur++;
				switch (e) {
				case '"': s.push_back('"'); break;
				case '\\': s.push_back('\\'); break;
				case '/': s.push_back('/'); break;
				case 'b': s.push_back('\b'); break;
				case 'f': s.push_back('\f'); break;
				case 'n': s.push_back('\n'); break;
				case 'r': s.push_back('\r'); break;
				case 't': s.push_back('\t'); break;
				case 'u': {
					unsigned cp;
					if (!Hex4(cp)) return Fail("bad \\u escape");
					if (cp >= 0xD800 && cp <= 0xDBFF && end - cur >= 6 && cur[0] == '\\' && cur[1] == 'u') {
						cur += 2;
						unsigned lo;
						if (!Hex4(lo)) return Fail("bad surrogate");
						cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
					}
					AppendUtf8(s, cp);
					break;
				}
				default: return Fail("bad escape");
				}
			}
			return Fail("unterminated string");
		}

		bool ParseValue(Json& out, int depth) {
			if (depth > 64) return Fail("too deep");
			SkipWs();
			if (cur >= end) return Fail("unexpected end");
			char c = *cur;
			if (c == '{') {
				++cur;
				out = Json::Object();
				SkipWs();
				if (cur < end && *cur == '}') { ++cur; return true; }
				for (;;) {
					SkipWs();
					std::string key;
					if (!ParseString(key)) return false;
					SkipWs();
					if (cur >= end || *cur != ':') return Fail("expected ':'");
					++cur;
					Json v;
					if (!ParseValue(v, depth + 1)) return false;
					out.m_Object[key] = std::move(v);
					SkipWs();
					if (cur < end && *cur == ',') { ++cur; continue; }
					if (cur < end && *cur == '}') { ++cur; return true; }
					return Fail("expected ',' or '}'");
				}
			}
			if (c == '[') {
				++cur;
				out = Json::Array();
				SkipWs();
				if (cur < end && *cur == ']') { ++cur; return true; }
				for (;;) {
					Json v;
					if (!ParseValue(v, depth + 1)) return false;
					out.m_Array.push_back(std::move(v));
					SkipWs();
					if (cur < end && *cur == ',') { ++cur; continue; }
					if (cur < end && *cur == ']') { ++cur; return true; }
					return Fail("expected ',' or ']'");
				}
			}
			if (c == '"') {
				std::string s;
				if (!ParseString(s)) return false;
				out = Json(s);
				return true;
			}
			if (Literal("true")) { out = Json(true); return true; }
			if (Literal("false")) { out = Json(false); return true; }
			if (Literal("null")) { out = Json(); return true; }
			// number
			std::string num;
			while (cur < end && (strchr("+-0123456789.eE", *cur) != nullptr)) num.push_back(*cur++);
			if (num.empty()) return Fail("unexpected character");
			// from_chars: independent of the process locale (the game may change it)
			const char* first = num.c_str();
			if (*first == '+') ++first;
			double d = 0.0;
			auto res = std::from_chars(first, num.c_str() + num.size(), d);
			if (res.ec != std::errc() || res.ptr != num.c_str() + num.size()) return Fail("bad number");
			out = Json(d);
			return true;
		}
	};
};

} // namespace Mvm
