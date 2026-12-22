#!/usr/bin/env python3
"""Normalise utest.h JUnit XML in place so CI reporters see failures.

utest.h writes a failed test as <testcase name="..">raw message</testcase>
(not escaped, no <failure>) and a passed one as an empty <testcase>. This
rewrites each non-empty testcase as
  <testcase name=".."><failure message="first line">escaped body</failure></testcase>
and makes every <testsuite>/<testsuites> carry correct tests= and failures=.
Idempotent. Exit 0 on success, 2 on missing/unparseable input.
Usage: junit-normalize.py FILE...
"""
import re
import sys
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape, quoteattr

CASE = re.compile(r'<testcase name="([^"]*)">(.*?)</testcase>', re.S)


def _wrap(m):
    name, body = m.group(1), m.group(2)
    if body.strip() == "" or body.lstrip().startswith("<failure"):
        return m.group(0)
    first = body.strip().splitlines()[0]
    return ('<testcase name="%s"><failure message=%s>%s</failure></testcase>'
            % (name, quoteattr(first), escape(body)))


def _fix_counts(text, root):
    cases = list(root.iter("testcase"))
    total = len(cases)
    fails = sum(1 for c in cases if c.find("failure") is not None)

    def fix(tag):
        def sub(m):
            attrs = m.group(1)
            for key, val in (("tests", total), ("failures", fails)):
                if re.search(r'\b%s="%d"' % (key, val), attrs):
                    continue
                if re.search(r'\b%s="' % key, attrs):
                    attrs = re.sub(r'\b%s="[^"]*"' % key, '%s="%d"' % (key, val), attrs)
                else:
                    attrs += ' %s="%d"' % (key, val)
            return "<%s%s>" % (tag, attrs)
        return sub

    for tag in ("testsuites", "testsuite"):
        text = re.sub(r"<%s(\s[^>]*)>" % tag, fix(tag), text, count=1)
    return text


def normalise(text):
    text = CASE.sub(_wrap, text)
    root = ET.fromstring(text)  # raises ParseError if still invalid
    text = _fix_counts(text, root)
    ET.fromstring(text)
    return text


def main(paths):
    if not paths:
        print("usage: junit-normalize.py FILE...", file=sys.stderr)
        return 2
    for p in paths:
        try:
            with open(p, encoding="utf-8") as f:
                old = f.read()
            new = normalise(old)
        except (OSError, ET.ParseError, UnicodeDecodeError) as e:
            print("junit-normalize: %s: %s" % (p, e), file=sys.stderr)
            return 2
        if new != old:
            with open(p, "w", encoding="utf-8") as f:
                f.write(new)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
