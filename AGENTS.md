# Agent instructions

Read [README.md](README.md) for product and build entry points. This is the standalone screenshot application; do not copy display-brightness, recovery, scheduling, licensing or main-product identity behavior into it.

Preserve unrelated changes and local artifacts. Never commit, push, package, sign, install, upload or publish without explicit user authorization. Use an explicit reviewed public file allowlist, never `git add .`. Do not publish local handoff/QA reports or browser profiles.

Run `verify.ps1` for code changes after checking its isolated-test boundaries. Do not run live screenshot, clipboard or startup-setting tests without specific authorization. Builds do not establish physical mixed-monitor or HDR fidelity.

## Agent skills

### Issue tracker

GitHub Issues in `yinjunonly/hdr-screenshot-assistant`; see [issue tracker](docs/agents/issue-tracker.md).

### Triage labels

Five default canonical roles; see [triage labels](docs/agents/triage-labels.md).

### Domain docs

Single context, created lazily; see [domain documentation](docs/agents/domain.md).
