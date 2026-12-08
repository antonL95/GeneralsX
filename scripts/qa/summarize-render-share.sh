#!/bin/sh
set -eu
export LC_ALL=C

for log in "$@"; do
    awk -v name="$(basename "$log")" '
        function median(arr, n,    i, j, t) {
            if (n == 0) return "na"
            for (i = 2; i <= n; i++) { t = arr[i]; for (j = i - 1; j >= 1 && arr[j] > t; j--) arr[j + 1] = arr[j]; arr[j + 1] = t }
            return arr[int((n + 1) / 2)]
        }
        function field(key,    i, kv) { for (i = 3; i <= NF; i++) { split($i, kv, "="); if (kv[1] == key) return kv[2] } return "" }
        /^TEST render-time / && field("frame") >= 100 {
            n++; us[n] = field("us"); cull[n] = field("cull_ms"); skinr[n] = field("skin_render_ms")
        }
        /^TEST layer-skin / && field("frame") >= 100 { k++; skin[k] = field("us") }
        /^TEST map-load / { load = $3 " " $4 }
        /^TEST asset-load / {
            if (field("frame") <= 1) { lt += field("texture_ms"); lm += field("model_ms"); la += field("anim_ms") }
            else {
                mn++; mt += field("texture_ms"); mm += field("model_ms"); ma += field("anim_ms")
                if (field("main_frame_ms") > mx) mx = field("main_frame_ms")
            }
        }
        END {
            printf "%s frames=%d frame_us=%s cull_ms=%s skin_render_ms=%s skin_us=%s %s load_texture_ms=%.0f load_model_ms=%.0f load_anim_ms=%.0f mid_lines=%d mid_texture_ms=%.0f mid_model_ms=%.0f mid_anim_ms=%.0f max_main_frame_ms=%.0f\n",
                name, n, median(us, n), median(cull, n), median(skinr, n), median(skin, k), load, lt, lm, la, mn, mt, mm, ma, mx
        }' "$log"
done
