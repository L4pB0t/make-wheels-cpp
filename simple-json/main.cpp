#include <variant>
#include <vector>
#include <unordered_map>
#include <string>
#include <string_view>
#include <charconv>
// - 此头文件是文本处理库的一部分。
// - https://cppreference.cn/w/cpp/header/charconv

#include <regex>
// - 正则表达式库提供了一个表示正则表达式的类，
// 正则表达式是一种用于在字符串中执行模式匹配的微型语言。
// - https://cppreference.cn/w/cpp/regex

#include "print.h"

struct JSONObject;

using JSONDict = std::unordered_map<std::string, JSONObject>;
using JSONList = std::vector<JSONObject>;


struct JSONObject {
    std::variant<
    //- 类模板 std::variant 表示一个类型安全的 联合体。
    //- https://cppreference.cn/w/cpp/utility/variant

        std::monostate, 
        //- 单元类型，用作 std::variant 中行为良好的空替代, 在 JSONObject 数据模型中 充当 null 值。
        //- https://cppreference.cn/w/cpp/utility/variant/monostate

        bool, 
        int,  
        double, 
        std::string, 
        //- 基本数据类型：布尔值、整数、浮点数和字符串。

        JSONList, 
        JSONDict
        //- 复合数据类型：数组和对象。

        > inner;

    void do_print() const {
    //- 在 C++ 中，成员函数声明末尾的 const 关键字是一个非常重要的约束。
    //  它的核心作用是：承诺该函数不会修改对象的状态。
        printnl(inner);
    }

    template <class T>
    bool is() const {
        return std::holds_alternative<T>(inner);
    }

    template <class T>
    T const &get() const {
        return std::get<T>(inner);
    }

    template <class T>
    T &get() {
        return std::get<T>(inner);
    }
};

template <class T>
std::optional<T> try_parse_num(std::string_view str) {
    T value;
    auto res = std::from_chars(str.data(), str.data() + str.size(), value);
    //- 来自 <charconv> 头文件的 std::from_chars 函数尝试将字符串解析为指定类型的数字。
    //  它返回一个包含解析结果的结构体，包含错误代码和指向未解析部分的指针。

    if (res.ec == std::errc() && res.ptr == str.data() +  str.size()) {
    //- 通过查看返回值的 ec 成员是否等于 std::errc() 来检查解析是否成功。
    //  同时，确保 ptr 成员指向字符串的末尾，表示整个字符串都被成功解析。
        return value;
    }

    return std::nullopt;
}

char unescaped_char(char ch) {
    switch (ch) {
        case 'n': return '\n';
        case 'r': return '\r';
        case '0': return '\0';
        case 'v': return '\v';
        case 'a': return '\a';
        case 'b': return '\b';
        case 'f': return '\f';
        case 't': return '\t';
        default: return ch;
    }
}

std::pair<JSONObject, size_t> parse(std::string_view json) {
    if (json.empty()) {
        return {JSONObject{std::monostate{}}, 0};
    } else if (size_t off = json.find_first_not_of(" \n\r\t\v\f\0"); off != 0 && off != json.npos){
        auto [obj, eaten] = parse(json.substr(off));
        return {std::move(obj), eaten + off};

    } else if ('0' <= json[0] && json[0] <= '9' || json[0] == '+' || json[0] == '-') {
        std::regex num_re{"[+-]?[0-9]+(\\.[0-9]*)?([eE][+-]?[0-9]+)?"};
        std::cmatch match;
        if (std::regex_search(json.data(), json.data() + json.size(), match, num_re)) {
            std::string str = match.str();
            if (auto num = try_parse_num<int>(str); num.has_value()) {
                return {JSONObject{*num}, str.size()};
            }

            if (auto num = try_parse_num<double>(str); num.has_value()) {
                return {JSONObject{*num}, str.size()};
            }
        }
        return {JSONObject{std::monostate{}}, 0};

    } else if (json[0] == '"') {
        std::string str;
        enum {
            Raw,
            Escaped,
        } phase = Raw;
        size_t i;
        for (i = 1;i < json.size(); ++i) {
            char ch = json[i];
            if (phase == Raw) {
                if (ch == '\\') {
                    phase = Escaped;
                } else if (ch == '"') {
                    i += 1;
                    break;
                } else {
                    str += ch;
                }
            } else if (phase == Escaped) {
                str += unescaped_char(ch);
                phase = Raw;
            }
        }
        return {JSONObject{std::move(str)}, i};

    } else if (json[0] == '[') {
        std::vector<JSONObject> res;
        size_t i;
        for (i = 1; i < json.size();) {
            if (json[i] == ']') {
                i += 1;
                break;
            } 
            auto [obj, eaten] = parse(json.substr(i));
            if (eaten == 0) {
                i = 0;
                break;
            }

            res.push_back(std::move(obj));
            i += eaten;

            if (json[i] == ',') {
                i += 1;
            }
        }
        return {JSONObject{std::move(res)}, i};
    
    } else if (json[0] == '{') {
        std::unordered_map<std::string, JSONObject> res;
        size_t i;
        for (i = 1; i < json.size();) {
            if (json[i] == '}') {
                i += 1;
                break;
            }
            auto [key_obj,key_eaten] = parse(json.substr(i));
            if (key_eaten == 0) {
                i = 0;
                break;
            }
            i += key_eaten;
            if (!std::holds_alternative<std::string>(key_obj.inner)) {
                //- 检查变体 v 是否持有替代类型 T。
                //  如果 T 在 Types... 中没有且仅出现一次，则此调用格式错误。
                //- https://cppreference.cn/w/cpp/utility/variant/holds_alternative
                i = 0;
                break;
            }

            if (json[i] == ':') {
                i += 1;
            }

            std:: string key = std::move(std::get<std::string>(key_obj.inner));
            auto [value_obj, value_eaten] = parse(json.substr(i));
            if (value_eaten == 0) {
                i = 0;
                break;
            }
            i += value_eaten;

            res.try_emplace(std::move(key), std::move(value_obj));
            if (json[i] == ',') {
                i += 1;
            }
        }  
        return {JSONObject{std::move(res)}, i};

    }

    return {JSONObject{std::monostate{}}, 0};
}

template <class ...Fs>
struct overloaded : Fs... {
    using Fs::operator()...;
};

template <class ...Fs>
overloaded(Fs...) -> overloaded<Fs...>;

int main() {
    std::string_view str = R"JSON("name")JSON";
    //- R"..." 的主要作用是忽略字符串内部的所有转义字符（比如反斜杠 \ ），
    //  让字符串的内容保持“所见即所得”。
    //- "JSON( 和 )JSON": 这是分隔符 (Delimiter)。
    //  标准格式是 R"delimiter(内容)delimiter"。
    auto [obj, eaten] = parse(str);
    print(obj);
    std::visit(
        overloaded{
            [&] (int val) {
                print("int is:", val);
            },
            [&] (double val) {
                print("double is:", val);
            },
            [&] (std::string val) {
                print("string is:", val);
            },
            [&] (auto val) {
                print("unknown object is:", val);
            },
        },
        obj.inner);
    // auto const &dict = obj.get<JSONDict>();
    // print("My name is", dict.at("name").get<std::string>());

    // auto const &school = dict.at("school");
    // auto do_visit = [&] (auto &do_visit, JSONObject const &school) -> void {
    //     std::visit([&] (auto const &school) {
    //     //- std::visit 是一个用于访问 std::variant 中存储的值的函数模板。
    //     //  它接受一个访问者函数和一个或多个 std::variant 对象作为参数，
    //     //  并根据 std::variant 当前持有的类型调用访问者
    //     //- https://cppreference.cn/w/cpp/utility/variant/visit2
    //         if constexpr (std::is_same_v<std::decay_t<decltype(school)>, JSONList>) {
    //             for (auto const &subschool : school) {
    //                 do_visit(do_visit, subschool);
    //             }
    //         } else  {
    //             print("I purchased my diploma from", school);
    //         }
    //     }, school.inner);
    // };

    // do_visit(do_visit, school);
    return 0;
}