#!/usr/bin/env python3
import pathlib
import subprocess

from fetch_etsi import REFERENCE, download, verify

DOCUMENT = {
    "name": "rtca_do-260b_draft_v4.2",
    "url": "https://www.anteni.net/adsb/Doc/1090-WP30-18-DRAFT_DO-260B-V42.pdf",
    "sha256": "bbb44e33359f1f03053d8733776f4dc8b922b2a60de824fec80b9869502247cf",
}


def main():
    pdf = pdf_path()
    data = download(DOCUMENT["url"])
    verify(data, DOCUMENT["sha256"], DOCUMENT["url"])
    pdf.write_bytes(data)
    subprocess.run(["pdftotext", "-layout", str(pdf), str(text_path())], check=True)
    print(f"{pdf.name} and {text_path().name} written")


def pdf_path():
    return REFERENCE / f"{DOCUMENT['name']}.pdf"


def text_path():
    return REFERENCE / f"{DOCUMENT['name']}.txt"


if __name__ == "__main__":
    main()
