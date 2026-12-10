# QtCurve Unified - recovered artifact seed

This bundle collects the QtCurve Unified patches and Debian 13 build helper retained in the ChatGPT Library. It is an artifact set, not a complete source checkout, not a Git repository, and not proof that the patches still apply to the latest source tree.

## Contents

- `patches/01-gtk4-generator-v1.patch` - GTK4 CSS dialect added to the existing GTK3 generator.
- `patches/02-gtk-configurator-integration-v1.patch` - generate GTK3 and GTK4 themes from the standalone configurator.
- `patches/03-live-configurator-v1.patch` - live mode and backups for files replaced by Apply.
- `patches/04-gtk-theme-settings-v1.patch` - independent GTK2/GTK3/GTK4 theme and font settings, safe settings-file updates, and tests.
- `scripts/05-configurator-ui-nocsd-v2.sh` - checked local merge for NoCSD Advanced Settings, About, and TDE page. Run `--check` before considering `--apply`.
- `scripts/06-build-deb13-v5.sh` - Debian 13 / Devuan package builder; expects an already configured and built source tree plus a sibling GTK-NoCSD checkout.

## Intended patch sequence

The retained patch contexts indicate this order:

1. `01-gtk4-generator-v1.patch`
2. `02-gtk-configurator-integration-v1.patch`
3. `03-live-configurator-v1.patch`
4. `04-gtk-theme-settings-v1.patch`
5. Run `scripts/05-configurator-ui-nocsd-v2.sh --check`; inspect the diff; only then use `--apply` if the target tree is the intended one.
6. Build and test the source tree, then use `scripts/06-build-deb13-v5.sh` only after satisfying its prerequisites.

This order is inferred from the patch contexts and the retained build helper's prerequisite checks. It has not been validated against a fresh checkout in this session.

## Required bootstrap checks

Before applying anything to a source checkout:

- verify its upstream and exact base commit;
- inspect `git status --short` and preserve all local changes;
- run `git apply --check` for each patch in sequence;
- apply one patch at a time and inspect the resulting diff;
- run the GTK generator tests and actual GTK3/GTK4 runtime validation;
- run the existing Qt5, Qt6, GTK2 and TDE build/tests.

The original full QtCurve Unified source tree and its exact base commit were not present among the retained artifacts. Do not treat this bundle as a substitute for that source tree.

## Project bootstrap status

- Project ID intended for gpt2codex: `qtcurve-unified`.
- Queue Issue #97 was created prematurely. It is not approval to run Codex and must not be treated as proof that a local project/workspace has been registered.
- The gpt2codex Bridge registration actions were not available in the current ChatGPT tool connection, so no Bridge project registration or local workspace creation has been performed.
- No Git repository was created.
