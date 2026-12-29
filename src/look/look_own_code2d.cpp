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
	for (size_t i = 0; i < code.size();) {
		if (code.compare(i, 2, "//") == 0) {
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

bool defines(const std::string &raw, const std::string &function, std::set<std::string> &seen) {
	const std::string code = without_comments(raw);
	for (size_t at = code.find(function); at != std::string::npos; at = code.find(function, at + 1)) {
		size_t after = at + function.size();
		while (after < code.size() && std::isspace((unsigned char)code[after]) != 0) {
			++after;
		}
		if ((at == 0 || !in_a_name(code[at - 1])) && after < code.size() && code[after] == '(') {
			return true;
		}
	}
	const std::string include = "#include";
	for (size_t at = code.find(include); at != std::string::npos; at = code.find(include, at + 1)) {
		const size_t from = code.find('"', at);
		const size_t to = from == std::string::npos ? from : code.find('"', from + 1);
		if (to == std::string::npos || code.find('\n', at) < to) {
			continue;
		}
		const std::string path = code.substr(from + 1, to - from - 1);
		if (!seen.insert(path).second) {
			continue;
		}
		const Ref<ShaderInclude> file = ResourceLoader::get_singleton()->load(String::utf8(path.c_str()), "ShaderInclude");
		if (file.is_valid() && defines(file->get_code().utf8().get_data(), function, seen)) {
			return true;
		}
	}
	return false;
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

// One user's code as it stands next to the others': `mark` keeps its names
// apart, `entry` is the function we call (also when an included file holds it),
// `r_uniforms` are the uniforms declared before it.
std::string kept_apart(const std::string &raw, const std::string &mark, const std::string &entry, std::set<std::string> &r_uniforms) {
	const std::string code = without_comments(raw);
	std::string out;
	std::set<std::string> names{ entry };
	std::set<std::string> macros;
	int depth = 0;
	size_t from = 0; // of the statement at the top level being read
	const auto finish = [&](size_t to, char ended_by) {
		std::string statement = code.substr(from, to - from);
		from = to;
		const std::string head = statement.substr(0, statement.find_first_of("=:([{;"));
		const std::string name = last_name(head);
		const bool is_uniform = (" " + head).find("uniform ") != std::string::npos;
		if (is_uniform && head.find("group_uniforms") == std::string::npos) {
			if (!r_uniforms.insert(name).second) {
				statement = std::string(std::count(statement.begin(), statement.end(), '\n'), '\n');
			}
		} else if (!name.empty() && !is_uniform && ended_by != ' ') {
			names.insert(name);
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
			if (line.compare(0, 8, "#define ") == 0) {
				macros.insert(last_name(line.substr(0, line.find_first_of(" (\n", line.find_first_not_of(' ', 8)))));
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
	for (const std::string &name : names) {
		if (name != "look_color" && name != "look_move" && macros.count(name) == 0) {
			before += "#define " + name + " bb_" + mark + "_" + name + "\n";
			after += "#undef " + name + "\n";
		}
	}
	for (const std::string &name : macros) {
		after += "#undef " + name + "\n";
	}
	return before + out + after;
}

// Renames every variable and parameter `code` declares.
std::string with_private_names(const std::string &code) {
	static const char *const TYPES[] = { "float", "int", "uint", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec4", "uvec4" };
	std::set<std::string> declared;
	std::string out;
	for (const bool collecting : { true, false }) {
		std::string before; // the word before this one, while only spaces lie between
		for (size_t i = 0; i < code.size();) {
			if (code.compare(i, 2, "//") == 0) {
				i = std::min(code.find('\n', i), code.size());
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
				const bool is_member = i > 0 && code[i - 1] == '.';
				if (collecting) {
					if (std::find(std::begin(TYPES), std::end(TYPES), before) != std::end(TYPES) && word.compare(0, 3, "bb_") != 0) {
						declared.insert(word);
					}
				} else {
					out += !is_member && declared.count(word) != 0 ? "bb_l_" + word : word;
				}
				before = word;
				i = end;
			}
		}
	}
	return out;
}

} // namespace

bool look_code_defines2d(const String &code, const char *function) {
	std::set<std::string> seen;
	return defines(code.utf8().get_data(), function, seen);
}

String look_own_code_text2d(const LookOwnCode2D &own, String &rest) {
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
	rest = String::utf8(with_private_names(rest.utf8().get_data()).c_str());
	return String::utf8(text.c_str());
}

String status_own_code_text2d(const std::vector<String> &surfaces, String &rest) {
	std::string text;
	std::string choice;
	std::set<std::string> uniforms;
	for (size_t k = 0; k < surfaces.size(); ++k) {
		const std::string mark = "own" + std::to_string(k);
		text += kept_apart(surfaces[k].utf8().get_data(), mark, "status_surface", uniforms);
		choice += "\tif (bb_which == " + std::to_string(k) + ") { return bb_" + mark + "_status_surface(bb_base, bb_p, bb_time, bb_amount); }\n";
	}
	text += "vec4 bb_own_surface(int bb_which, vec4 bb_base, vec2 bb_p, float bb_time, float bb_amount) {\n" + choice + "\treturn bb_base;\n}\n";
	rest = String::utf8(with_private_names(rest.utf8().get_data()).c_str());
	return String::utf8(text.c_str());
}

} // namespace BlastBullets2D
