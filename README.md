# QtCurve Unified for Debian 13

Downstream QtCurve integration and backport project targeting Debian 13.

## Project identity

- gpt2codex project ID: `qtcurve-unified`
- GitHub repository: `Pitriss/qtcurve-unified-deb13`
- Default branch: `main`
- Git author: `Pitriss` (GitHub noreply address)

## Current repository state

This initial repository commit is a recovery/bootstrap seed, not a complete
QtCurve source checkout. It preserves the available GTK3/GTK4 generator,
configurator, GTK settings and Debian packaging artifacts under
`recovery/qtcurve-unified-artifact-seed/`.

The previous complete working tree and its exact source base commit were not
available in the recovery materials. Therefore, none of the retained patches
has been applied to a newly selected upstream tree in this repository. The
README inside the retained archive is preserved as captured; its bootstrap
status section describes the state before this repository was created.

Before implementation:

1. Select and record the exact upstream QtCurve source revision.
2. Inspect the complete recovered patch/helper set.
3. Run `git apply --check` in the documented order against that exact revision.
4. Preserve upstream licensing and copyright notices when importing source.
5. Validate GTK3 and GTK4 CSS with their actual runtimes, not only text tests.

## Intended scope

Maintain the existing Qt5, Qt6, GTK2 and TDE/TQt3 implementations while
continuing the independent GTK3 and GTK4 CSS integration. GTK2 remains a native
engine; GTK3 and GTK4 use separate CSS dialects. GTK settings must remain
separate from GNOME and TDE desktop configuration.

## Recovered artifacts

See `recovery/qtcurve-unified-artifact-seed/README.md` for the inventory,
retained checksums, intended patch order and limitations.
