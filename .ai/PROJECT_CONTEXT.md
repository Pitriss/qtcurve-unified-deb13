# QtCurve Unified project context

Project ID: `qtcurve-unified`.

## Goal

Maintain a downstream QtCurve integration/backport for Debian 13. Preserve
existing Qt5, Qt6, GTK2 and TDE/TQt3 behavior while developing independent GTK3
and GTK4 CSS theme generation. GTK2 remains a native engine. GTK3 and GTK4 must
use their own CSS dialects. GTK configuration must remain separate from GNOME
and TDE desktop configuration.

## Repository recovery state

The initial public repository commit contains recovered patches and helper
scripts under `recovery/qtcurve-unified-artifact-seed/`. It does not contain the
previous complete QtCurve Unified source tree, and the exact source base commit
for the retained patches has not been established. Do not apply the patches
blindly or assume their recorded order is valid for an arbitrary upstream
revision. First select a source revision, inspect the worktree and validate
each patch with `git apply --check`.

## Safety and scope

- Do not start Codex or Queue work without a separate explicit approval.
- Preserve existing Qt5, Qt6, GTK2 and TDE/TQt3 behavior.
- Keep TDE installation paths under `/opt/trinity` where applicable.
- GTK2, GTK3 and GTK4 theme/font settings are independent.
- Do not modify GNOME or TDE desktop settings from the GTK configurator.
- Do not overwrite user-owned GTK CSS or unrelated settings.
- Keep Debian 13 packaging and runtime compatibility in scope.
- Preserve upstream license and copyright notices when source is imported.
