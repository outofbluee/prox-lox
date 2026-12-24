"""Prepare one static Web Panel resource for the firmware image."""

import argparse
import gzip
from pathlib import Path
import re


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("html", "config", "copy"))
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    data = args.source.read_bytes()
    if args.mode == "html":
        # Keep the source HTML portable for a regular static development server.
        data = re.sub(rb'''(\b(?:href|src)=["'])(?=(?:css|js|vendor)/)''',
                      rb"\g<1>/assets/", data)
    elif args.mode == "config":
        data, count = re.subn(
            rb"""^([ \t]*apiBaseUrl:[ \t]*)(?:"[^"\r\n]*"|'[^'\r\n]*')""",
            rb'\g<1>"/api"', data, flags=re.MULTILINE)
        if count != 1:
            parser.error(f"expected exactly one apiBaseUrl literal in {args.source}")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("wb") as output:
        with gzip.GzipFile(filename="", fileobj=output, mode="wb", mtime=0) as compressed:
            compressed.write(data)


if __name__ == "__main__":
    main()
