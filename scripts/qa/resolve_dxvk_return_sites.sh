#!/bin/bash
set -euo pipefail

if [[ $# != 2 ]]; then
    printf 'Usage: %s BINARY CAPTURE_DIRECTORY\n' "$0" >&2
    exit 2
fi

binary=$1
capture=$2
temporary=$(mktemp -d "$capture/return-sites.XXXXXX")
trap 'rm -rf -- "$temporary"' EXIT

awk -F '\t' '
    FNR == 1 {
        if ($(NF-1) != "image_base" || $NF != "return_address") exit 2
        next
    }
    $(NF-1) != "0x0" && $NF != "0x0" { print $(NF-1), $NF }
' "$capture/draw-sources.tsv" "$capture/creations.tsv" | LC_ALL=C sort -u > "$temporary/sites"

printf 'image_base\treturn_address\tsymbol\n' > "$temporary/symbols"
while read -r base; do
    awk -v base="$base" '$1 == base { print $2 }' "$temporary/sites" > "$temporary/addresses"
    while read -r address; do
        printf '0x%x\n' "$((address - 1))"
    done < "$temporary/addresses" > "$temporary/return-pcs"
    atos -o "$binary" -l "$base" -fullPath -inlineFrames -d DXVK_ATOS_END -f "$temporary/return-pcs" > "$temporary/inline-frames"
    awk '
        $0 == "DXVK_ATOS_END" { print (site == "" ? "-" : site); site=""; next }
        site == "" && /(^|\/)(Core|GeneralsMD|Generals|Patches|Tests)\/.*:[1-9][0-9]*\)$/ { site=$0 }
    ' "$temporary/inline-frames" > "$temporary/lines"
    if [[ $(wc -l < "$temporary/addresses") != "$(wc -l < "$temporary/lines")" ]]; then
        printf 'atos returned the wrong number of rows for %s\n' "$base" >&2
        exit 1
    fi
    paste "$temporary/addresses" "$temporary/lines" |
        awk -v base="$base" '{ print base "\t" $0 }' >> "$temporary/symbols"
done < <(cut -d ' ' -f1 "$temporary/sites" | uniq)
mv "$temporary/symbols" "$capture/return-symbols.tsv"
