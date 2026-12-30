#!/usr/bin/env python3
"""Build or publish the Pascal GitHub Wiki from the in-repository docs/ guide.

    python3 scripts/sync_wiki.py --out-dir /tmp/pascal-wiki
    python3 scripts/sync_wiki.py --push [--wiki-url https://github.com/OWNER/REPO.wiki.git]

Keeping the player manual inside docs/ means every release Setup Pack .zip ships
an offline copy with working relative links and screenshots, while this script
publishes the exact same pages (plus _Sidebar.md, _Footer.md, and images/) to
GitHub's .wiki.git repository with rewritten Wiki slugs.
"""
from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
DOCS = REPO / "docs"

# Ordered (source_in_docs, wiki_slug, sidebar_label) entries.
WIKI_PAGES: list[tuple[str, str, str]] = [
    ("FEATURES.md", "Home", "Overview & All Settings"),
    ("GETTING-STARTED.md", "Getting-Started-and-Presets", "Getting Started & Presets"),
    ("WIDESCREEN-AND-MAPS.md", "Wide-Screen-UI-Maps-and-Database", "Wide-Screen UI, Maps & Database"),
    ("INTEL-AND-FUSION.md", "Combat-Intel-Negotiation-and-Fusion", "Combat Intel, Talk & Fusion"),
    ("TRANSLATIONS.md", "Translations-and-Script-Patches", "Translations & Script Patches"),
    ("GAMEPLAY-AND-ACCESSIBILITY.md", "Broken-Spells-Comfort-and-Accessibility", "Broken Spells, Comfort & Accessibility"),
    ("CHALLENGE-MODE.md", "Challenge-Mode", "Challenge Mode"),
    ("TECHNICAL.md", "Technical-Notes", "Technical Notes"),
]

DOC_TO_SLUG = {src: slug for src, slug, _ in WIKI_PAGES}


def heading_slug(heading: str) -> str:
    return re.sub(r"[^\w\- ]", "", heading.lower()).strip().replace(" ", "-")


def infer_repo_web_url(explicit: str | None = None) -> str | None:
    raw = explicit
    if not raw:
        proc = subprocess.run(
            ["git", "-C", str(REPO), "remote", "get-url", "origin"],
            capture_output=True, text=True
        )
        if proc.returncode == 0:
            raw = proc.stdout.strip()
    if not raw:
        return None
    raw = re.sub(r"(\.wiki)?\.git$", "", raw)
    ssh_scheme = re.match(r"^ssh://(?:[^@]+@)?([^/:]+)(?::\d+)?/(.+)$", raw)
    if ssh_scheme:
        return f"https://{ssh_scheme.group(1)}/{ssh_scheme.group(2).strip('/')}"
    ssh_match = re.match(r"^git@([^:]+):(.+)$", raw)
    if ssh_match:
        return f"https://{ssh_match.group(1)}/{ssh_match.group(2).strip('/')}"
    if raw.startswith(("http://", "https://")):
        return raw.rstrip("/")
    return None


def infer_wiki_git_url(explicit: str | None = None, repo_web_url: str | None = None) -> str | None:
    if explicit:
        return explicit
    web = repo_web_url or infer_repo_web_url()
    return f"{web}.wiki.git" if web else None


def rewrite_target(target: str, repo_web_url: str | None, branch: str) -> str:
    if target.startswith(("http://", "https://", "mailto:", "#")):
        return target
    path_part, sep, anchor = target.partition("#")
    norm = Path(path_part).as_posix()

    # Images inside docs/images/ stay at images/<file> inside the wiki repo.
    if norm.startswith("images/") or norm.startswith("docs/images/"):
        img_name = Path(norm).name
        return f"images/{img_name}{sep}{anchor}"

    # Sibling docs/*.md links become Wiki page slugs.
    base_name = Path(norm).name
    if norm == base_name and base_name in DOC_TO_SLUG:
        return f"{DOC_TO_SLUG[base_name]}{sep}{anchor}"
    if norm.startswith("docs/") and base_name in DOC_TO_SLUG:
        return f"{DOC_TO_SLUG[base_name]}{sep}{anchor}"

    # Parent repo files (e.g. ../README.md, ../translations/README.md, ../LICENSE).
    resolved = (DOCS / norm).resolve()
    if resolved.is_relative_to(REPO):
        rel = resolved.relative_to(REPO).as_posix()
        if repo_web_url:
            return f"{repo_web_url}/blob/{branch}/{rel}{sep}{anchor}"
        return f"{rel}{sep}{anchor}"
    return target


def rewrite_markdown(text: str, repo_web_url: str | None, branch: str) -> str:
    # Protect fenced code blocks from link rewriting.
    blocks: list[str] = []

    def stash_code(match: re.Match[str]) -> str:
        blocks.append(match.group(0))
        return f"\x00CODEBLOCK_{len(blocks) - 1}\x00"

    work = re.sub(r"```.*?```", stash_code, text, flags=re.S)

    def repl_md(match: re.Match[str]) -> str:
        prefix, link, suffix = match.group(1), match.group(2), match.group(3)
        return f"{prefix}{rewrite_target(link, repo_web_url, branch)}{suffix}"

    work = re.sub(r"(\]\()([^)\s]+)(\))", repl_md, work)

    def repl_attr(match: re.Match[str]) -> str:
        attr, link, quote = match.group(1), match.group(2), match.group(3)
        return f"{attr}{rewrite_target(link, repo_web_url, branch)}{quote}"

    work = re.sub(r'((?:src|href)=")([^"]+)(")', repl_attr, work)

    for idx, block in enumerate(blocks):
        work = work.replace(f"\x00CODEBLOCK_{idx}\x00", block)
    return work


def build_sidebar(repo_web_url: str | None) -> str:
    lines = ["### Pascal Player Guide", ""]
    for _, slug, label in WIKI_PAGES:
        if slug == "Technical-Notes":
            lines.extend(["", "### Architecture & Modding", ""])
        lines.append(f"- [{label}]({slug})")
    if repo_web_url:
        lines.extend([
            "",
            "### Repository",
            "",
            f"- [Main README]({repo_web_url}#readme)",
            f"- [Releases & Setup Packs]({repo_web_url}/releases)",
        ])
    return "\n".join(lines) + "\n"


def build_footer() -> str:
    return (
        "Pascal: native static-recompilation PC port of *Shin Megami Tensei* (1992, Super Famicom). "
        "Built on RetroPortingToolKit/snesrecomp & recomp-ui with AI coding tools (Claude Opus 5.6, Gemini Carbon & GPT-6.3 Astra), "
        "directed and playtested by devberry-m. Original game © Atlus; independent non-commercial fan project.\n"
    )


def validate_wiki_dir(out_dir: Path, repo_web_url: str | None = None, branch: str = "main") -> list[str]:
    errors: list[str] = []
    pages = {p.stem: p for p in out_dir.glob("*.md")}
    blob_prefix = f"{repo_web_url.rstrip('/')}/blob/{branch}/" if repo_web_url else None
    for md_path in sorted(out_dir.glob("*.md")):
        if md_path.stem.startswith("_") and md_path.stem == "_Footer":
            continue
        text = re.sub(r"```.*?```", "", md_path.read_text(encoding="utf-8"), flags=re.S)
        links = re.findall(r"\]\(([^)\s]+)\)", text) + re.findall(r'(?:src|href)="([^"]+)"', text)
        for link in links:
            if blob_prefix and link.startswith(blob_prefix):
                rel_and_anchor = link[len(blob_prefix):]
                path_part, _, anchor = rel_and_anchor.partition("#")
                repo_target = REPO / path_part
                if not repo_target.exists():
                    errors.append(f"{md_path.name}: missing repo file {link}")
                    continue
                if anchor and repo_target.suffix.lower() == ".md":
                    headings = [
                        heading_slug(h)
                        for h in re.findall(r"^#+ (.+)$", repo_target.read_text(encoding="utf-8"), re.M)
                    ]
                    if anchor not in headings:
                        errors.append(f"{md_path.name}: missing anchor #{anchor} in {path_part}")
                continue
            if link.startswith(("http://", "https://", "mailto:")):
                continue
            path_part, _, anchor = link.partition("#")
            if not path_part:
                target_md = md_path
            elif path_part.startswith("images/"):
                img_file = out_dir / path_part
                if not img_file.is_file():
                    errors.append(f"{md_path.name}: missing image {link}")
                continue
            elif path_part in pages:
                target_md = pages[path_part]
            elif (REPO / path_part).exists():
                repo_target = REPO / path_part
                if anchor and repo_target.suffix.lower() == ".md":
                    headings = [
                        heading_slug(h)
                        for h in re.findall(r"^#+ (.+)$", repo_target.read_text(encoding="utf-8"), re.M)
                    ]
                    if anchor not in headings:
                        errors.append(f"{md_path.name}: missing anchor #{anchor} in {path_part}")
                continue
            else:
                errors.append(f"{md_path.name}: unknown wiki target {link}")
                continue
            if anchor:
                headings = [
                    heading_slug(h)
                    for h in re.findall(r"^#+ (.+)$", target_md.read_text(encoding="utf-8"), re.M)
                ]
                if anchor not in headings:
                    errors.append(f"{md_path.name}: missing anchor #{anchor} in {target_md.name}")
    return errors


def build_wiki(out_dir: Path, repo_web_url: str | None = None, branch: str = "main") -> list[Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    written: list[Path] = []

    for src_name, slug, _ in WIKI_PAGES:
        src = DOCS / src_name
        if not src.is_file():
            raise FileNotFoundError(f"Missing docs source page: {src}")
        rewritten = rewrite_markdown(src.read_text(encoding="utf-8"), repo_web_url, branch)
        dest = out_dir / f"{slug}.md"
        dest.write_text(rewritten, encoding="utf-8")
        written.append(dest)

    sidebar = out_dir / "_Sidebar.md"
    sidebar.write_text(build_sidebar(repo_web_url), encoding="utf-8")
    written.append(sidebar)

    footer = out_dir / "_Footer.md"
    footer.write_text(build_footer(), encoding="utf-8")
    written.append(footer)

    src_images = DOCS / "images"
    dst_images = out_dir / "images"
    if dst_images.exists():
        shutil.rmtree(dst_images)
    if src_images.is_dir():
        dst_images.mkdir(parents=True, exist_ok=True)
        for img in sorted(src_images.iterdir()):
            if img.is_file():
                shutil.copy2(img, dst_images / img.name)
                written.append(dst_images / img.name)

    errors = validate_wiki_dir(out_dir, repo_web_url=repo_web_url, branch=branch)
    if errors:
        raise ValueError("Wiki validation failed:\n  " + "\n  ".join(errors))
    return written


def _wiki_commit_identity(repo: Path) -> tuple[str, str]:
    def get_cfg(scope: str, key: str) -> str:
        proc = subprocess.run(
            ["git", "-C", str(repo), "config", scope, "--get", key],
            capture_output=True, text=True
        )
        return proc.stdout.strip() if proc.returncode == 0 else ""

    name = get_cfg("--local", "user.name")
    email = get_cfg("--local", "user.email")
    if not name or not email:
        proc_n = subprocess.run(["git", "-C", str(repo), "config", "--get", "user.name"], capture_output=True, text=True)
        proc_e = subprocess.run(["git", "-C", str(repo), "config", "--get", "user.email"], capture_output=True, text=True)
        name = name or (proc_n.stdout.strip() if proc_n.returncode == 0 else "")
        email = email or (proc_e.stdout.strip() if proc_e.returncode == 0 else "")
    if not email or "noreply" not in email.lower():
        raise RuntimeError(
            "Refusing to commit to the public Wiki without a repo-local noreply user.email. "
            "Set `git config --local user.name ...` and `git config --local user.email ...@...noreply.github.com` first."
        )
    return name or "github-actions[bot]", email


def push_wiki(wiki_url: str, repo_web_url: str | None, branch: str, message: str) -> None:
    if wiki_url.startswith("-"):
        raise ValueError(f"Invalid wiki URL: {wiki_url}")
    commit_name, commit_email = _wiki_commit_identity(REPO)
    scanner = REPO / "scripts" / "scan_release.py"
    with tempfile.TemporaryDirectory(prefix="pascal-wiki-") as tmp:
        clone_dir = Path(tmp) / "wiki"
        subprocess.run(["git", "clone", "--", wiki_url, str(clone_dir)], check=True)
        subprocess.run(["git", "-C", str(clone_dir), "config", "--local", "user.name", commit_name], check=True)
        subprocess.run(["git", "-C", str(clone_dir), "config", "--local", "user.email", commit_email], check=True)
        for old in clone_dir.iterdir():
            if old.name == ".git":
                continue
            if old.is_dir():
                shutil.rmtree(old)
            else:
                old.unlink()
        build_wiki(clone_dir, repo_web_url=repo_web_url, branch=branch)
        subprocess.run([sys.executable, "-B", str(scanner), "--all", str(clone_dir)], check=True)
        subprocess.run(["git", "-C", str(clone_dir), "add", "-A"], check=True)
        status = subprocess.run(
            ["git", "-C", str(clone_dir), "status", "--porcelain"],
            capture_output=True, text=True, check=True
        ).stdout.strip()
        if not status:
            print("Wiki is already up to date.")
            return
        subprocess.run(["git", "-C", str(clone_dir), "commit", "-m", message], check=True)
        subprocess.run(["git", "-C", str(clone_dir), "push"], check=True)
        print(f"Published Wiki updates to {wiki_url}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out-dir", type=Path, help="Export the generated Wiki markdown and images to this folder")
    parser.add_argument("--push", action="store_true", help="Clone, update, scan, commit, and push to the .wiki.git remote")
    parser.add_argument("--repo-url", help="Public GitHub repository URL (inferred from origin remote when omitted)")
    parser.add_argument("--wiki-url", help="Git URL of the .wiki.git remote (inferred from --repo-url or origin)")
    parser.add_argument("--branch", default="main", help="Repository branch used for root-file links (default: main)")
    parser.add_argument("-m", "--message", default="Sync player guide from docs/", help="Commit message for --push")
    args = parser.parse_args(argv)

    if not args.out_dir and not args.push:
        parser.error("pass --out-dir DIR to build a local Wiki folder, or --push to publish to GitHub Wiki")

    repo_web_url = infer_repo_web_url(args.repo_url)
    if args.out_dir:
        written = build_wiki(args.out_dir, repo_web_url=repo_web_url, branch=args.branch)
        print(f"Built {len(written)} Wiki files in {args.out_dir}")

    if args.push:
        wiki_url = infer_wiki_git_url(args.wiki_url, repo_web_url)
        if not wiki_url:
            parser.error("cannot infer .wiki.git remote; pass --wiki-url or set git remote 'origin'")
        push_wiki(wiki_url, repo_web_url, args.branch, args.message)
    return 0


if __name__ == "__main__":
    sys.exit(main())
