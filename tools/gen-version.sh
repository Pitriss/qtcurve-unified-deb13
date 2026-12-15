#!/usr/bin/env bash

# call with
# $ gen-version.sh <output file> <orig version> <git executable>

OUTPUT=$1
ORIG_VERSION=$2
GIT=$3

print_file() {
    cat <<EOF
#include <qtcurve-utils/utils.h>
QTC_EXPORT const char*
qtcVersion()
{
    return "$1";
}
EOF
}

if [[ -z $GIT ]]; then
    GIT=$(which git 2> /dev/null)
fi

# qtcVersion() is serialized into stylerc and used by upstream compatibility
# checks. Downstream release tags (for example v0.3.1) must not change it.
VERSION=$ORIG_VERSION
if [[ -n $GIT ]]; then
    SOURCE_REVISION=$("$GIT" describe --always 2>/dev/null || true)
    [[ -z $SOURCE_REVISION ]] || echo "QTCURVE_SOURCE_REVISION=${SOURCE_REVISION}"
fi

print_file "$VERSION" > "$OUTPUT".$$

if [[ -f "$OUTPUT" ]] && diff -q "$OUTPUT" "$OUTPUT".$$ > /dev/null; then
    rm "$OUTPUT".$$
else
    mv "$OUTPUT".$$ "$OUTPUT"
fi
