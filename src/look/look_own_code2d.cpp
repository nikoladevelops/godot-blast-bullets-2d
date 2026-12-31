#include "look/look_own_code2d.hpp"

#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/shader_include.hpp>

#include <algorithm>
#include <cctype>
#include <iterator>
#include <set>
#include <string>

using namespace godot;

namespace BlastBullets2D {

namespace {

bool in_a_name(char c) {
	return std::isalnum((unsigned char)c) != 0 || c == '_';
}

std::string without_comments(const std::string &code) {
	std::string out;
	out.reserve(code.size());
	bool in_text = false; // a path holds "//" too
	for (size_t i = 0; i < code.size();) {
		if (code[i] == '"' || code[i] == '\n') {
			in_text = code[i] == '"' && !in_text;
			out += code[i++];
		} else if (in_text) {
			out += code[i++];
		} else if (code.compare(i, 2, "//") == 0) {
			i = std::min(code.find('\n', i), code.size());
		} else if (code.compare(i, 2, "/*") == 0) {
			const size_t end = code.find("*/", i + 2);
			i = end == std::string::npos ? code.size() : end + 2;
			out += ' ';
		} else {
			out += code[i++];
		}
	}
	return out;
}

// The code of a user with the files it includes pasted in, so that what they
// name belongs to this piece like the rest. What cannot be loaded or leads back
// to itself stays as it is: Godot says so. `open`: the files being read.
std::string with_includes(const std::string &raw, const String &folder, std::vector<String> &open) {
	const std::string code = without_comments(raw);
	const std::string include = "#include";
	std::string out;
	size_t done = 0;
	for (size_t at = code.find(include); at != std::string::npos; at = code.find(include, at + 1)) {
		const size_t line_end = std::min(code.find('\n', at), code.size());
		const size_t from = code.find('"', at);
		const size_t to = from == std::string::npos ? from : code.find('"', from + 1);
		if (to == std::string::npos || to > line_end) {
			continue;
		}
		String path = String::utf8(code.substr(from + 1, to - from - 1).c_str());
		if (path.is_relative_path()) {
			path = folder.path_join(path).simplify_path();
		}
		if (std::find(open.begin(), open.end(), path) != open.end() || !ResourceLoader::get_singleton()->exists(path, "ShaderInclude")) {
			continue;
		}
		const Ref<ShaderInclude> file = ResourceLoader::get_singleton()->load(path, "ShaderInclude");
		if (file.is_null()) {
			continue;
		}
		open.push_back(path);
		out.append(code, done, at - done);
		out += with_includes(file->get_code().utf8().get_data(), path.get_base_dir(), open) + "\n";
		open.pop_back();
		done = to + 1;
	}
	return out.append(code, done, std::string::npos);
}

// The last name in `text` (of a declaration's part before its "=", "(" ...).
std::string last_name(const std::string &text) {
	size_t end = text.size();
	while (end > 0 && !in_a_name(text[end - 1])) {
		--end;
	}
	size_t begin = end;
	while (begin > 0 && in_a_name(text[begin - 1])) {
		--begin;
	}
	return text.substr(begin, end - begin);
}

// What a statement at the top level declares: `const float A = 1.0, B[2] = ...`
// two names, a function or a struct one. Not the types of arrays (`vec2[2] A`).
std::vector<std::string> declared_names(const std::string &statement) {
	std::vector<std::string> found;
	std::string part; // of the declaration being read, up to its value
	bool has_value = false;
	int inside = 0; // of the brackets of a size or a value
	for (const char c : statement) {
		if (inside == 0 && (c == '(' || c == '{') && !has_value) {
			break; // the parameters of a function, the members of a struct
		}
		if (c == '(' || c == '{' || c == '[') {
			++inside;
		} else if (c == ')' || c == '}' || c == ']') {
			--inside;
		} else if (inside > 0) {
			continue;
		} else if (c == ',' || c == ';') {
			found.push_back(last_name(part));
			part.clear();
			has_value = false;
		} else if (c == '=' || c == ':') {
			has_value = true;
		} else if (!has_value) {
			part += c;
		}
	}
	found.push_back(last_name(part));
	found.erase(std::remove(found.begin(), found.end(), std::string()), found.end());
	return found;
}

// "x", "rgb": also the parts of a vector.
bool is_swizzle_name(const std::string &name) {
	const auto only = [&name](const char *letters) { return name.find_first_not_of(letters) == std::string::npos; };
	return name.size() <= 4 && (only("xyzw") || only("rgba") || only("stpq"));
}

// Such names cannot be a macro ("color.r"): they are written out in the text.
// The members of a struct keep theirs, they are read behind a dot, too.
std::string with_swizzle_names(const std::string &code, const std::set<std::string> &names, const std::string &mark) {
	std::string out;
	char before = ' '; // the last sign that is no space
	bool struct_ahead = false;
	bool in_struct = false;
	for (size_t i = 0; i < code.size();) {
		const char c = code[i];
		if (!in_a_name(c)) {
			if (c == '{') {
				in_struct = struct_ahead;
				struct_ahead = false;
			} else if (c == '}') {
				in_struct = false;
			}
			before = std::isspace((unsigned char)c) != 0 ? before : c;
			out += c;
			++i;
			continue;
		}
		size_t end = i;
		while (end < code.size() && in_a_name(code[end])) {
			++end;
		}
		const std::string word = code.substr(i, end - i);
		struct_ahead = struct_ahead || word == "struct";
		out += before != '.' && !in_struct && names.count(word) != 0 ? "bb_" + mark + "_" + word : word;
		before = 'a';
		i = end;
	}
	return out;
}

// One user's code as it stands next to the others': `mark` keeps its names
// apart, `entry` is the function we call (also when an included file holds it),
// `r_uniforms` are the uniforms declared before it.
std::string kept_apart(const std::string &raw, const std::string &mark, const std::string &entry, std::set<std::string> &r_uniforms) {
	const std::string code = without_comments(raw); // (its files are in it: look_code_of2d)
	std::string out;
	std::set<std::string> names{ entry };
	std::set<std::string> macros;
	int depth = 0;
	size_t from = 0; // of the statement at the top level being read
	const auto finish = [&](size_t to, char ended_by) {
		std::string statement = code.substr(from, to - from);
		from = to;
		const std::vector<std::string> found = ended_by == ' ' ? std::vector<std::string>() : declared_names(statement);
		const std::string head = " " + statement.substr(0, statement.find_first_of("=:({;"));
		if (head.find("group_uniforms") != std::string::npos) {
			// names no variable
		} else if (head.find("uniform ") == std::string::npos) {
			names.insert(found.begin(), found.end());
		} else if (!found.empty() && !r_uniforms.insert(found.front()).second) {
			statement = std::string(std::count(statement.begin(), statement.end(), '\n'), '\n');
		}
		out += statement;
	};
	for (size_t i = 0; i < code.size(); ++i) {
		const char c = code[i];
		if (c == '#' && depth == 0) { // to the end of the line, "\" goes on
			finish(i, ' ');
			size_t end = code.find('\n', i);
			while (end != std::string::npos && end > 0 && code[end - 1] == '\\') {
				end = code.find('\n', end + 1);
			}
			end = std::min(end, code.size());
			const std::string line = code.substr(i, end - i);
			if (line.compare(0, 7, "#define") == 0) {
				macros.insert(last_name(line.substr(0, line.find_first_of(" \t(\r", std::min(line.find_first_not_of(" \t", 7), line.size())))));
			}
			out += line;
			from = end;
			i = end - 1;
		} else if (c == '{') {
			++depth;
		} else if (c == '}') {
			depth = std::max(depth - 1, 0);
			if (depth == 0 && (i + 1 >= code.size() || code.find_first_not_of(" \t\r\n", i + 1) == std::string::npos || code[code.find_first_not_of(" \t\r\n", i + 1)] != ';')) {
				finish(i + 1, c);
			}
		} else if (c == ';' && depth == 0) {
			finish(i + 1, c);
		}
	}
	out += code.substr(std::min(from, code.size()));
	std::string before;
	std::string after = "\n";
	std::set<std::string> swizzles;
	for (const std::string &name : names) {
		if (is_swizzle_name(name) && macros.count(name) == 0) {
			swizzles.insert(name);
		} else if (name != "look_color" && name != "look_move" && macros.count(name) == 0) {
			before += "#define " + name + " bb_" + mark + "_" + name + "\n";
			after += "#undef " + name + "\n";
		}
	}
	for (const std::string &name : macros) {
		after += "#undef " + name + "\n";
	}
	return before + (swizzles.empty() ? out : with_swizzle_names(out, swizzles, mark)) + after;
}

// Gives every variable, parameter, struct member and function `code` declares a
// name nobody else has. Not renamed: what begins with bb_ / BB_ (ours already)
// and look_ (functions we lend to the users' code).
std::string with_private_names(const std::string &code) {
	static const char *const TYPES[] = { "float", "int", "uint", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec4", "uvec4", "BbSpot", "BbPath" };
	const auto is_open = [](const std::string &word) {
		return word.compare(0, 3, "bb_") == 0 || word.compare(0, 3, "BB_") == 0 || word.compare(0, 5, "look_") == 0;
	};
	std::set<std::string> declared;
	std::set<std::string> structs; // variables with members of ours: ".a" of anything else is a color's
	std::string out;
	for (const bool collecting : { true, false }) {
		std::string before; // the word before this one, while only spaces lie between
		std::string last; // the word before this one, whatever lies between
		for (size_t i = 0; i < code.size();) {
			if (code.compare(i, 2, "//") == 0) {
				const size_t end = std::min(code.find('\n', i), code.size());
				if (!collecting) {
					out.append(code, i, end - i);
				}
				i = end;
			} else if (!in_a_name(code[i])) {
				if (code[i] != ' ') {
					before.clear();
				}
				if (!collecting) {
					out += code[i];
				}
				++i;
			} else {
				size_t end = i;
				while (end < code.size() && in_a_name(code[end])) {
					++end;
				}
				const std::string word = code.substr(i, end - i);
				if (collecting) {
					if (std::find(std::begin(TYPES), std::end(TYPES), before) != std::end(TYPES) && !is_open(word)) {
						declared.insert(word);
						if (before.compare(0, 2, "Bb") == 0) {
							structs.insert(word);
						}
					}
				} else {
					const bool is_swizzle = i > 0 && code[i - 1] == '.' && structs.count(last) == 0;
					out += !is_swizzle && declared.count(word) != 0 ? "bb_l_" + word : word;
				}
				before = word;
				last = word;
				i = end;
			}
		}
	}
	return out;
}

// Both parts of a shader of ours, with the users' code between them: Godot
// takes a uniform for every local of its name, also in functions above it.
void make_private(String &head, String &rest) {
	const std::string first = head.utf8().get_data();
	const std::string border = "\n//=\n";
	const std::string all = with_private_names(first + border + rest.utf8().get_data());
	const size_t at = all.find(border);
	head = String::utf8(all.substr(0, at).c_str());
	rest = String::utf8(all.substr(at + border.size()).c_str());
}

} // namespace

String look_code_of2d(const Ref<ShaderInclude> &include) {
	const String text = include->get_code();
	if (!text.contains("#include")) {
		return text;
	}
	std::vector<String> open{ include->get_path() };
	return String::utf8(with_includes(text.utf8().get_data(), include->get_path().get_base_dir(), open).c_str());
}

bool look_code_defines2d(const String &text, const char *function) {
	const std::string code = without_comments(text.utf8().get_data());
	const std::string name = function;
	for (size_t at = code.find(name); at != std::string::npos; at = code.find(name, at + 1)) {
		const size_t after = code.find_first_not_of(" \t\r\n", at + name.size());
		if ((at == 0 || !in_a_name(code[at - 1])) && after != std::string::npos && code[after] == '(') {
			return true;
		}
	}
	return false;
}

String shader_with_private_names2d(const String &code) {
	return String::utf8(with_private_names(code.utf8().get_data()).c_str());
}

String look_own_code_text2d(const LookOwnCode2D &own, String &head, String &rest) {
	std::string text;
	std::string choice;
	std::set<std::string> uniforms;
	for (size_t k = 0; k < own.pictures.size(); ++k) {
		const std::string mark = "own" + std::to_string(k);
		text += kept_apart(own.pictures[k].utf8().get_data(), mark, "look_picture", uniforms);
		choice += "\tif (bb_which == " + std::to_string(k) + ") { return bb_" + mark + "_look_picture(bb_p, bb_time, bb_seed, bb_heat); }\n";
	}
	if (own.colors || own.moves) {
		text += kept_apart(own.whole.utf8().get_data(), "whole", "look_picture", uniforms);
	}
	if (!own.pictures.empty()) {
		text += "vec4 bb_own_picture(int bb_which, vec2 bb_p, float bb_time, float bb_seed, inout float bb_heat) {\n" + choice + "\treturn vec4(1.0);\n}\n";
	}
	make_private(head, rest);
	return String::utf8(text.c_str());
}

String status_own_code_text2d(const std::vector<String> &surfaces, String &head, String &rest) {
	std::string text;
	std::string choice;
	std::set<std::string> uniforms;
	for (size_t k = 0; k < surfaces.size(); ++k) {
		const std::string mark = "own" + std::to_string(k);
		text += kept_apart(surfaces[k].utf8().get_data(), mark, "status_surface", uniforms);
		choice += "\tif (bb_which == " + std::to_string(k) + ") { return bb_" + mark + "_status_surface(bb_base, bb_p, bb_time, bb_amount); }\n";
	}
	text += "vec4 bb_own_surface(int bb_which, vec4 bb_base, vec2 bb_p, float bb_time, float bb_amount) {\n" + choice + "\treturn bb_base;\n}\n";
	make_private(head, rest);
	return String::utf8(text.c_str());
}

} // namespace BlastBullets2D
