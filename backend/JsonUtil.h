#ifndef JSON_UTIL_H
#define JSON_UTIL_H

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <cctype>
#include <cstdlib>
#include <stdexcept>
#include <iomanip>

namespace JsonUtil {

inline std::string escape(const std::string& input) {
    std::ostringstream oss;
    for (unsigned char c : input) {
        switch (c) {
            case '\"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b";  break;
            case '\f': oss << "\\f";  break;
            case '\n': oss << "\\n";  break;
            case '\r': oss << "\\r";  break;
            case '\t': oss << "\\t";  break;
            default:
                if (c < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c) << std::dec;
                } else {
                    oss << static_cast<char>(c);
                }
        }
    }
    return oss.str();
}

inline std::string quote(const std::string& s) {
    return "\"" + escape(s) + "\"";
}

// Minimal flat JSON object parser supporting strings, numbers, booleans, and null.
// Perfect for REST API request bodies.
class ObjectParser {
private:
    const std::string& src;
    size_t pos = 0;

    void skipWs() {
        while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos]))) {
            ++pos;
        }
    }

    std::string parseString() {
        if (pos >= src.size() || src[pos] != '\"') {
            throw std::runtime_error("Expected '\"' in JSON string");
        }
        ++pos;
        std::string out;
        while (pos < src.size()) {
            char c = src[pos++];
            if (c == '\"') return out;
            if (c == '\\' && pos < src.size()) {
                char esc = src[pos++];
                switch (esc) {
                    case '\"': out += '\"'; break;
                    case '\\': out += '\\'; break;
                    case '/':  out += '/';  break;
                    case 'b':  out += '\b'; break;
                    case 'f':  out += '\f'; break;
                    case 'n':  out += '\n'; break;
                    case 'r':  out += '\r'; break;
                    case 't':  out += '\t'; break;
                    case 'u': {
                        if (pos + 4 <= src.size()) {
                            std::string hex = src.substr(pos, 4);
                            pos += 4;
                            unsigned int code = 0;
                            std::istringstream iss(hex);
                            iss >> std::hex >> code;
                            if (code < 0x80) out += static_cast<char>(code);
                            else out += '?';
                        }
                        break;
                    }
                    default: out += esc; break;
                }
            } else {
                out += c;
            }
        }
        throw std::runtime_error("Unterminated JSON string");
    }

    std::string parseRawValue() {
        skipWs();
        if (pos >= src.size()) return "";
        if (src[pos] == '\"') {
            return parseString();
        }
        size_t start = pos;
        while (pos < src.size() && src[pos] != ',' && src[pos] != '}' && src[pos] != ']') {
            ++pos;
        }
        std::string raw = src.substr(start, pos - start);
        while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back()))) {
            raw.pop_back();
        }
        if (raw == "null") return "";
        return raw;
    }

public:
    explicit ObjectParser(const std::string& input) : src(input) {}

    std::map<std::string, std::string> parse() {
        std::map<std::string, std::string> result;
        skipWs();
        if (src.empty()) return result;
        if (pos >= src.size() || src[pos] != '{') {
            throw std::runtime_error("Expected JSON object starting with '{'");
        }
        ++pos;
        skipWs();
        if (pos < src.size() && src[pos] == '}') {
            ++pos;
            return result;
        }
        while (pos < src.size()) {
            skipWs();
            std::string key = parseString();
            skipWs();
            if (pos >= src.size() || src[pos] != ':') {
                throw std::runtime_error("Expected ':' after JSON key");
            }
            ++pos;
            std::string val = parseRawValue();
            result[key] = val;
            skipWs();
            if (pos < src.size() && src[pos] == ',') {
                ++pos;
                continue;
            }
            if (pos < src.size() && src[pos] == '}') {
                ++pos;
                break;
            }
            throw std::runtime_error("Expected ',' or '}' in JSON object");
        }
        return result;
    }
};

inline std::map<std::string, std::string> parseObject(const std::string& json) {
    ObjectParser parser(json);
    return parser.parse();
}

inline std::string urlDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out += ' ';
        } else if (s[i] == '%' && i + 2 < s.size()) {
            std::string hex = s.substr(i + 1, 2);
            char* endPtr = nullptr;
            long val = std::strtol(hex.c_str(), &endPtr, 16);
            if (endPtr == hex.c_str() + 2) {
                out += static_cast<char>(val);
                i += 2;
            } else {
                out += s[i];
            }
        } else {
            out += s[i];
        }
    }
    return out;
}

inline std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

inline std::string toUpper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

inline std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace JsonUtil

#endif // JSON_UTIL_H
