"""tools/check_portability.py: objects that MSVC leaks when a loop returns them."""

import unittest

from tools.check_portability import returned_from_loops

LOOP = """Ref<Shader> settle() {
	while (true) {
		const Ref<Shader> made = next();
		if (works(made)) {
			return made;
		}
		drop();
	}
}"""


class ReturnedFromLoops(unittest.TestCase):
    def found(self, text: str) -> list[tuple[int, str]]:
        return returned_from_loops(text.split("\n"))

    def test_an_object_of_a_loop_that_may_go_on(self) -> None:
        self.assertEqual(self.found(LOOP), [(3, "made")])
        self.assertEqual(self.found(LOOP.replace("while (true)", "for (int i = 0; i < 3; ++i)")), [(3, "made")])

    def test_declared_before_the_loop(self) -> None:
        text = LOOP.replace("\t\tconst Ref<Shader> made", "\t\tmade").replace("\twhile", "\tRef<Shader> made;\n\twhile", 1)
        self.assertEqual(self.found(text), [])

    def test_numbers_pointers_and_blocks_that_always_return(self) -> None:
        self.assertEqual(self.found(LOOP.replace("const Ref<Shader> made", "int made")), [])
        self.assertEqual(self.found(LOOP.replace("const Ref<Shader> made", "Shader *made")), [])
        self.assertEqual(self.found("A f() {\n\tfor (A a : all) {\n\t\tif (a.ok()) {\n\t\t\tA b = a;\n\t\t\treturn b;\n\t\t}\n\t}\n}"), [])


if __name__ == "__main__":
    unittest.main()
