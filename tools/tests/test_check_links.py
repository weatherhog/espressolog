"""check-links.py on small trees built for the purpose."""
import os
import tempfile
import unittest

from util import load

links = load("check-links.py")

DOC = """# Top

## A `snake_case` heading: yes!

## _Emphasis_ here

## Tom &amp; Jerry

Setext Title
------------

## Dup

## Dup
"""


class Tree(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.files = []
        self.write("docs/a.md", DOC)
        for name in ("d/a(b).md", "d/my file.md", "Exists.md"):
            self.write(name, "")

    def write(self, path, text, tracked=True):
        full = os.path.join(self.tmp.name, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8") as f:
            f.write(text)
        if tracked and path not in self.files:
            self.files.append(path)

    def errors(self, text):
        links._ANCHORS.clear()
        self.write("r.md", text)
        return links.check(self.tmp.name, self.files)

    def assertBroken(self, text, reason):
        errors = self.errors(text)
        self.assertEqual(len(errors), 1, errors)
        self.assertIn(reason, errors[0])


class GoodLinks(Tree):
    def test_anchors(self):
        self.assertEqual(self.errors(
            "[1](docs/a.md#a-snake_case-heading-yes) [2](docs/a.md#emphasis-here)\n"
            "[3](docs/a.md#tom--jerry) [4](docs/a.md#setext-title)\n"
            "[5](docs/a.md#dup) [6](docs/a.md#dup-1) [7](#here)\n\n# Here\n"), [])

    def test_paths(self):
        self.assertEqual(self.errors(
            "[1](d/a(b).md) [2](d/my%20file.md) [3](<d/my file.md>)\n"
            "[4](docs/a.md?plain=1#L3) [5](docs/) [6](/docs/a.md)\n"
            '[7](docs/a.md "title") [8](docs/a.md#L2-L4)\n'), [])

    def test_external_links_are_not_fetched(self):
        self.assertEqual(self.errors(
            "[1](https://example.com/nope) [2](mailto:x@example.com)\n"), [])

    def test_code_and_comments_are_skipped(self):
        self.assertEqual(self.errors(
            "`[a](nope.md)` \\[b\\](nope.md) <!-- [c](nope.md) -->\n"
            "x `code\nmore` then [d](docs/a.md) and `y`\n\n"
            "````\n```\n[e](nope.md)\n```\n````\n\n"
            "~~~\n```\n[f](nope.md)\n~~~\n"), [])


class BrokenLinks(Tree):
    def test_missing_file(self):
        self.assertBroken("[a](missing.md)\n", "no such tracked file")

    def test_missing_image(self):
        self.assertBroken("![a](img.png)\n", "no such tracked file")

    def test_titles_in_quotes_and_parentheses(self):
        self.assertBroken("[a](missing.md 'title')\n", "no such tracked file")
        self.assertBroken("[a](missing.md (title))\n", "no such tracked file")

    def test_link_text_across_a_line_break(self):
        self.assertBroken("[the\nmissing doc](missing.md)\n", "r.md:1")

    def test_nested_brackets(self):
        self.assertBroken("[a [b [c]] d](missing.md)\n", "no such tracked file")

    def test_case_is_compared_whatever_the_filesystem_does(self):
        self.assertBroken("[a](EXISTS.md)\n", "no such tracked file")

    def test_untracked_file(self):
        self.write("untracked.md", "", tracked=False)
        self.assertBroken("[a](untracked.md)\n", "no such tracked file")

    def test_outside_the_repository(self):
        self.assertBroken("[a](../out.md)\n", "outside the repository")

    def test_missing_anchor(self):
        self.assertBroken("[a](docs/a.md#nothing)\n", "no heading")

    def test_anchor_case(self):
        self.assertBroken("[a](docs/a.md#Top)\n", "no heading")

    def test_link_after_a_closed_fence(self):
        self.assertBroken("~~~\n```\n~~~\n[a](missing.md)\n", "r.md:4")

    def test_link_after_a_code_span_across_a_line_break(self):
        self.assertBroken(
            "x `code\nmore` then [a](missing.md) and `y`\n", "r.md:2")


if __name__ == "__main__":
    unittest.main()
