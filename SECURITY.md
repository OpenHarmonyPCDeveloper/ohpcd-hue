# Security policy

[English](SECURITY.md) | [简体中文](SECURITY.zh-CN.md)

## Supported versions

Only the most recent release of ohpcd-hue (the HUE runtime) receives security fixes.

## Reporting a vulnerability

Report a security problem by email to **goblinrs@foxmail.com**, or through the
private reporting form of this repository ("Security" tab, "Report a
vulnerability").

Please do not open a public issue for a security problem. Include a
description, the affected version or commit, steps to reproduce, and the
impact you believe it has. You can expect an initial reply within 3 working
days. If a fix is warranted, a patch release is issued and the reporter is
credited in the release notes unless they prefer otherwise.

## Scope

Of particular interest for this project:

- any way to make the path translation of `hue-init` or of `libhueshim.so` produce a path outside the directory conventions of an image, including through symbolic links or directory file descriptors;
- any way to make a traced program perform a file operation that does not pass through the tracer;

Out of scope: Issues in third-party software (the HarmonyOS system, its SDK and the C library; report them to their
projects), and findings that require physical access to an unlocked machine.
