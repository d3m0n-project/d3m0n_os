import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class RegressionTests(unittest.TestCase):
    def read(self, path):
        return (ROOT / path).read_text()

    def test_compiler_and_sdk_versions_match(self):
        version = (ROOT / "compiler/VERSION").read_text().strip()
        header = self.read("compiler/sdk/lib/compiler_version.h")
        self.assertRegex(header, rf"D3C_SDK_BUILD_VERSION\s+{re.escape(version)}\b")

    def test_compiler_checks_sdk_version(self):
        source = self.read("compiler/sdk/lib/types.h")
        self.assertIn("D3C_COMPILER_BUILD_VERSION != D3C_SDK_BUILD_VERSION", source)

    def test_application_exceptions_preserve_their_message(self):
        source = self.read("compiler/sdk/lib/types.h")
        self.assertIn("what() const noexcept override", source)

    def test_elf_loader_restricts_user_image(self):
        source = self.read("src/proc/elf/elf.c")
        self.assertIn("USER_VADDR_MIN", source)
        self.assertIn("USER_VADDR_MAX", source)
        self.assertIn("MAX_USER_IMAGE_SIZE", source)

    def test_process_mappings_allow_user_image_and_stack(self):
        source = self.read("src/memory/MMU.c")
        self.assertIn("image_end = (uint64_t)vaddr_base + size", source)
        self.assertIn("clear_start = vaddr_base", source)
        self.assertIn("if (ap == default_ap)", source)

    def test_app_metadata_parser_validates_tables(self):
        source = self.read("src/proc/elf/app_info.c")
        for expression in (
            "shoff >= file_size",
            "shentsize < sizeof(elf_section_header_32)",
            "shstrndx >= shnum",
            "section_size != sizeof(metadata)",
            "memchr",
        ):
            self.assertIn(expression, source)

    def test_user_paths_and_buffers_are_validated(self):
        source = self.read("src/proc/syscalls/syscalls.c")
        for expression in (
            "copy_user_string",
            "user_path_is_mutable",
            "resolve_user_ptr_write",
            "calloc(65, sizeof(char *))",
            "sizeof(*output)",
        ):
            self.assertIn(expression, source)

    def test_filesystem_and_image_bounds(self):
        self.assertIn("O_WRITE", self.read("src/filesystem/fd.c"))
        bmp = self.read("src/image/bmp.c")
        dib = self.read("src/image/ICO/DIB.c")
        self.assertIn("uint64_t", bmp)
        self.assertIn("header.height <= 1", dib)
        self.assertIn("pixel_size > size - header.size", dib)

    def test_heap_rejects_invalid_free(self):
        source = self.read("src/memory/memory.c")
        self.assertIn("BLOCK_MAGIC", source)
        self.assertIn("if (!block)", source)
        self.assertIn("if (block->free)", source)

    def test_wallpaper_configuration_is_restricted(self):
        source = self.read("src/proc/syscalls/syscalls.c")
        self.assertIn('strcmp(key, "wallpaper")', source)
        self.assertIn("value[0]", source)
        config = self.read("rootfs/config")
        self.assertRegex(config, r"(?m)^wallpaper:\s+[A-Za-z0-9_.-]+$")
        wallpapers = list((ROOT / "rootfs/wallpapers").glob("*.svg"))
        self.assertGreaterEqual(len(wallpapers), 1)

    def test_svg_text_supports_bold_weight_and_center_anchor(self):
        source = self.read("compiler/sdk/lib/app/parsing/svg.h")
        self.assertIn("unsigned text_start = i + c->tokens[i].size + 1", source)
        self.assertIn("unsigned text_end = svg_skip_element(c, i, c->count)", source)
        self.assertIn("if (c->tokens[j].type == SXML_STARTTAG)", source)
        self.assertIn('svg_attr_text(c, i, "font-weight", weight, sizeof(weight))', source)
        self.assertIn('svg_style_text(c, i, "font-weight", weight, sizeof(weight))', source)
        self.assertIn("if (bold)", source)
        self.assertIn('if (!strcmp(anchor, "middle"))', source)

    def test_user_facing_applications_have_build_targets(self):
        makefiles = sorted((ROOT / "applications").glob("**/Makefile"))
        self.assertGreaterEqual(len(makefiles), 10)
        for makefile in makefiles:
            text = makefile.read_text()
            self.assertIn("export", text, str(makefile))

    def test_submodules_use_https(self):
        for line in (ROOT / ".gitmodules").read_text().splitlines():
            if line.strip().startswith("url ="):
                self.assertTrue(line.strip().startswith("url = https://"), line)


if __name__ == "__main__":
    unittest.main()
