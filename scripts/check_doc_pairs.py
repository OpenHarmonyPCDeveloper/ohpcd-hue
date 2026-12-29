#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""文档配对检查：每份中文文档都有同名的英文文档，两份的小节标题数量相同、级别序列相同。

用法（在仓库的任意位置运行都可以）：
    python scripts/check_doc_pairs.py

检查范围：docs/ 下全部以 .zh-CN.md 结尾的文件和不带这个后缀的 .md 文件，以及顶层的 README、CONTRIBUTING、
CODE_OF_CONDUCT、SECURITY 四对。X.zh-CN.md 必须有同名的 X.md，X.md 也必须有 X.zh-CN.md。两份文件里，围栏代码块
（``` 或 ~~~）之外以 # 开头的小节标题，数量和级别序列必须相同。

全部配对时退出码是 0。有不配对的地方时逐条列出（只写文件名和第一处不同的位置，不写文件内容），退出码是 1。
持续集成运行它；改了文档之后，提交之前也运行它。
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ZH = ".zh-CN.md"
EN = ".md"
TOP_LEVEL = ["README", "CONTRIBUTING", "CODE_OF_CONDUCT", "SECURITY"]
FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})")
HEADING = re.compile(r"^(#{1,6})\s")


def headings(path):
    """文件里小节标题的级别序列。围栏代码块里以 # 开头的行不算标题。"""
    levels, fence = [], None
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = FENCE.match(line)
            if m:
                mark = m.group(1)[0]
                if fence is None:
                    fence = mark
                elif fence == mark:
                    fence = None
                continue
            h = HEADING.match(line)
            if fence is None and h:
                levels.append(len(h.group(1)))
    return levels


def pairs(directory):
    """一个目录里的全部配对，写成 (中文名, 英文名)，按名字排序。只看 .md 文件，不看子目录。"""
    names = sorted(n for n in os.listdir(directory) if n.endswith(EN))
    out = []
    for n in names:
        if n.endswith(ZH):
            out.append((n, n[:-len(ZH)] + EN))
        elif n[:-len(EN)] + ZH not in names:
            out.append((n[:-len(EN)] + ZH, n))
    return out


def check(zh, en):
    """返回这对文件的问题说明；没有问题时返回 None。"""
    missing = [p for p in (zh, en) if not os.path.isfile(os.path.join(ROOT, p))]
    if missing:
        return "缺文件：%s" % "、".join(missing)
    a, b = headings(os.path.join(ROOT, zh)), headings(os.path.join(ROOT, en))
    if a == b:
        return None
    at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    return "小节标题不同（中文 %d 个，英文 %d 个；第一处不同是第 %d 个：中文 %s，英文 %s）" % (
        len(a), len(b), at + 1, "无" if at >= len(a) else "#" * a[at], "无" if at >= len(b) else "#" * b[at])


def main():
    found = [("docs/" + zh, "docs/" + en) for zh, en in pairs(os.path.join(ROOT, "docs"))]
    found += [(n + ZH, n + EN) for n in TOP_LEVEL]
    bad = 0
    for zh, en in sorted(found):
        problem = check(zh, en)
        if problem:
            bad += 1
            print("%s / %s：%s" % (zh, en, problem))
    print("文档配对检查：%d 对，%d 对不配对" % (len(found), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass
    sys.exit(main())
