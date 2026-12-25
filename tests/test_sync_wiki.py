import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from scripts import sync_wiki


class TestSyncWiki(unittest.TestCase):
    def test_rewrite_markdown_maps_docs_images_and_repo_files(self):
        sample = (
            "See [Presets](GETTING-STARTED.md#presets), "
            "[Language](FEATURES.md#language), "
            "[Translations](../translations/README.md), "
            "and ![Map](images/map.png).\n"
            "```md\n[Untouched](GETTING-STARTED.md)\n```\n"
        )
        out = sync_wiki.rewrite_markdown(
            sample, repo_web_url="https://github.com/devberry-m/pascal", branch="main"
        )
        self.assertIn("[Presets](Getting-Started-and-Presets#presets)", out)
        self.assertIn("[Language](Home#language)", out)
        self.assertIn("[Translations](https://github.com/devberry-m/pascal/blob/main/translations/README.md)", out)
        self.assertIn("![Map](images/map.png)", out)
        self.assertIn("[Untouched](GETTING-STARTED.md)", out)

    def test_infer_urls_from_ssh_and_https(self):
        ssh_url = "git" + "@" + "github.com:devberry-m/pascal.git"
        self.assertEqual(
            sync_wiki.infer_repo_web_url(ssh_url),
            "https://github.com/devberry-m/pascal",
        )
        self.assertEqual(
            sync_wiki.infer_wiki_git_url(repo_web_url="https://github.com/devberry-m/pascal"),
            "https://github.com/devberry-m/pascal.wiki.git",
        )

    def test_full_wiki_export_validates_links_and_anchors(self):
        for src_name, _, _ in sync_wiki.WIKI_PAGES:
            if not (sync_wiki.DOCS / src_name).is_file():
                self.skipTest(f"{src_name} not written yet")
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp) / "wiki"
            written = sync_wiki.build_wiki(
                out_dir, repo_web_url="https://github.com/devberry-m/pascal"
            )
            self.assertTrue((out_dir / "Home.md").is_file())
            self.assertTrue((out_dir / "_Sidebar.md").is_file())
            self.assertTrue((out_dir / "_Footer.md").is_file())
            self.assertGreater(len(written), len(sync_wiki.WIKI_PAGES))


if __name__ == "__main__":
    unittest.main()
