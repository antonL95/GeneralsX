file(MAKE_DIRECTORY "${OUTPUT_DIR}")
set(out_file "${OUTPUT_DIR}/LayerBuiltinSpirv.h")
set(header "#pragma once\n\n#include <cstdint>\n#include <span>\n\nnamespace RetailFX::BuiltinSpirv\n{\n\n")

set(shader_entries
    "LayerUiBatchVert:LayerUiBatch.vert"
    "LayerUiBatchTexturedFrag:LayerUiBatchTextured.frag"
    "LayerUiBatchDiffuseFrag:LayerUiBatchDiffuse.frag"
    "LayerUiBatchGrayscaleFrag:LayerUiBatchGrayscale.frag"
    "LayerCursorVert:LayerCursor.vert"
    "LayerCursorFrag:LayerCursor.frag"
    "LayerParticlesVert:LayerParticles.vert"
    "LayerParticlesFrag:LayerParticles.frag"
    "ParticleMotionComp:ParticleMotion.comp"
    "SmudgeBackdropVert:SmudgeBackdrop.vert"
    "SmudgeBackdropFrag:SmudgeBackdrop.frag"
    "WaterReflectionCopyVert:WaterReflectionCopy.vert"
    "WaterReflectionCopyFrag:WaterReflectionCopy.frag"
    "WaterReflectionOverlayVert:WaterReflectionOverlay.vert"
    "WaterReflectionOverlayFrag:WaterReflectionOverlay.frag"
)

foreach(entry IN LISTS shader_entries)
    string(REPLACE ":" ";" parts "${entry}")
    list(GET parts 0 sym)
    list(GET parts 1 filename)
    set(src "${SHADER_DIR}/${filename}")
    set(inc "${OUTPUT_DIR}/${sym}.inc")
    execute_process(
        COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 --vn "${sym}Data" -o "${inc}" "${src}"
        RESULT_VARIABLE rc
        OUTPUT_QUIET
        ERROR_VARIABLE err
    )
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "glslangValidator failed for ${src}: ${err}")
    endif()
    file(READ "${inc}" raw)
    string(REGEX REPLACE "^#pragma once\r?\n" "" raw "${raw}")
    string(REPLACE "const uint32_t ${sym}Data[" "inline constexpr std::uint32_t ${sym}Data[" raw "${raw}")
    string(APPEND header "${raw}\ninline constexpr std::span<const std::uint32_t> ${sym}(${sym}Data);\n\n")
endforeach()

string(APPEND header "}\n")
file(WRITE "${out_file}" "${header}")
