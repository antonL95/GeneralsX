set(WW3D2_SRC
    aabtree.cpp
    aabtree.h
    mapperoffset.h
    #aabtreebuilder.cpp
    #aabtreebuilder.h
    agg_def.cpp
    agg_def.h
    animatedsoundmgr.cpp
    animatedsoundmgr.h
    #animobj.cpp
    #animobj.h
    #assetmgr.cpp
    #assetmgr.h
    assetstatus.cpp
    assetstatus.h
    Backend/DX8Backend.cpp
    bitmaphandler.cpp
    bitmaphandler.h
    #boxrobj.cpp
    #boxrobj.h
    bwrender.cpp
    bwrender.h
    #camera.cpp
    #camera.h
    #classid.h # unused
    collect.cpp
    collect.h
    colorspace.h
    coltest.cpp
    coltest.h
    coltype.h
    composite.cpp
    composite.h
    #dazzle.cpp
    #dazzle.h
    #ddsfile.cpp
    #ddsfile.h
    #decalmsh.cpp
    #decalmsh.h
    decalsys.cpp
    decalsys.h
    distlod.cpp
    distlod.h
    dllist.h
    dx8caps.cpp
    dx8caps.h
    dx8fvf.cpp
    dx8fvf.h
    dx8indexbuffer.cpp
    dx8indexbuffer.h
    dx8list.h
    dx8polygonrenderer.cpp
    dx8polygonrenderer.h
    dx8renderer.cpp
    dx8renderer.h
    dx8rendererdebugger.cpp
    dx8rendererdebugger.h
    dx8texman.cpp
    dx8texman.h
    dx8vertexbuffer.cpp
    dx8vertexbuffer.h
    dx8webbrowser.cpp
    dx8webbrowser.h
    dx8wrapper.cpp
    dx8wrapper.h
    NativeEffectStub.cpp
    NativeEffectStub.h
    NativeResources.cpp
    NativeResources.h
    FrameMath.cpp
    FrameMath.h
    retailfx.cpp
    retailfx.h
    retailfxprogram.cpp
    retailfxprogram.h
    retailfxstate.cpp
    retailfxstate.h
    dynamesh.cpp
    dynamesh.h
    fixedfunctioncapture.cpp
    fixedfunctioncapture.h
    font3d.cpp
    font3d.h
    fontnames.h
    fontregistry.cpp
    fontregistry.h
    formconv.cpp
    formconv.h
    # GeneralsX @build fbraz 10/02/2026 BenderAI - FramGrab uses Windows-only VFW/AVI APIs (Phase 3 out-of-scope)
    #FramGrab.cpp
    #framgrab.h
    hanim.cpp
    hanim.h
    #hanimmgr.cpp
    #hanimmgr.h
    hcanim.cpp
    hcanim.h
    #hlod.cpp
    #hlod.h
    hmdldef.cpp
    hmdldef.h
    #hmorphanim.cpp
    #hmorphanim.h
    #hrawanim.cpp
    #hrawanim.h
    htree.cpp
    htree.h
    #htreemgr.cpp
    #htreemgr.h
    intersec.cpp
    intersec.h
    intersec.inl
    inttest.h
    layer.cpp
    layer.h
    layertexturehook.h
    #light.cpp
    #light.h
    #lightenvironment.cpp
    #lightenvironment.h
    line3d.cpp
    line3d.h
    #linegrp.cpp
    #linegrp.h
    #mapper.cpp
    #mapper.h
    matinfo.cpp
    matinfo.h
    matpass.cpp
    matpass.h
    #matrixmapper.cpp
    #matrixmapper.h
    #mesh.cpp
    #mesh.h
    #meshbuild.cpp
    #meshbuild.h
    meshdam.cpp
    meshdam.h
    #meshgeometry.cpp
    #meshgeometry.h
    #meshmatdesc.cpp
    #meshmatdesc.h
    #meshmdl.cpp
    #meshmdl.h
    #meshmdlio.cpp
    metalmap.cpp
    metalmap.h
    missingtexture.cpp
    missingtexture.h
    #motchan.cpp
    #motchan.h
    #nullrobj.cpp
    #nullrobj.h
    #part_buf.cpp
    #part_buf.h
    #part_emt.cpp
    #part_emt.h
    #part_ldr.cpp
    #part_ldr.h
    pivot.cpp
    pivot.h
    pointgr.cpp
    pointgr.h
    polyinfo.cpp
    polyinfo.h
    predlod.cpp
    predlod.h
    prim_anim.cpp
    prim_anim.h
    projector.cpp
    projector.h
    proto.cpp
    proto.h
    proxy.h
    rddesc.h
    #render2d.cpp
    #render2d.h
    render2dsentence.cpp
    render2dsentence.h
    RenderDevice.cpp
    RenderDevice.h
    RenderTextureConvert.cpp
    RenderTextureConvert.h
    RenderTextureDesc.cpp
    RenderTextureDesc.h
    RenderStateSnapshot.cpp
    RenderStateSnapshot.h
    RenderTextureDirtyRect.cpp
    RenderTextureDirtyRect.h
    RenderTextureFormat.cpp
    RenderTextureFormat.h
    RenderTextureSampler.cpp
    RenderTextureSampler.h
    RenderHeldArrays.cpp
    RenderHeldArrays.h
    RenderMeshRuns.cpp
    RenderMeshRuns.h
    RenderInstanceBatches.cpp
    RenderInstanceBatches.h
    RenderSortBatches.cpp
    RenderSortBatches.h
    RenderSkinStreams.cpp
    RenderSkinStreams.h
    RenderSkinGeometry.cpp
    RenderSkinGeometry.h
    RenderStaticMeshes.cpp
    RenderStaticMeshes.h
    RenderBonePaletteTree.cpp
    RenderBonePalettes.cpp
    RenderBonePalettes.h
    RenderEffectLayouts.cpp
    RenderEffectLayouts.h
    RenderVertexElements.cpp
    RenderVertexElements.h
    RenderTextureWW3DFormat.cpp
    RenderTextureWW3DFormat.h
    Renderer.h
    RenderPipelineCache.cpp
    RenderPipelineCache.h
    RenderPipelineList.cpp
    RenderPipelineList.h
    RetailPass.cpp
    RetailPass.h
    renderobjectrecycler.cpp
    renderobjectrecycler.h
    rendobj.cpp
    rendobj.h
    #rinfo.cpp
    #rinfo.h
    ringobj.cpp
    ringobj.h
    robjlist.h
    #scene.cpp
    #scene.h
    segline.cpp
    segline.h
    seglinerenderer.cpp
    seglinerenderer.h
    #shader.cpp
    #shader.h
    shattersystem.cpp
    shattersystem.h
    shdlib.h
    snappts.cpp
    snapPts.h
    sortingrenderer.cpp
    sortingrenderer.h
    soundlibrarybridge.h
    sphereobj.cpp
    sphereobj.h
    static_sort_list.cpp
    static_sort_list.h
    statistics.cpp
    statistics.h
    streak.cpp
    streak.h
    streakRender.cpp
    streakRender.h
    stripoptimizer.cpp
    stripoptimizer.h
    surfaceclass.cpp
    surfaceclass.h
    texproject.cpp
    texproject.h
    texture.cpp
    texture.h
    texturefilter.cpp
    texturefilter.h
    textureimage.cpp
    textureimage.h
    textureloader.cpp
    textureloader.h
    texturethumbnail.cpp
    texturethumbnail.h
    #vertmaterial.cpp
    #vertmaterial.h
    visrasterizer.cpp
    visrasterizer.h
    w3d_dep.cpp
    w3d_dep.h
    #w3d_file.h
    w3d_obsolete.h
    w3dbfmechunks.h
    w3dfxmaterial.h
    w3dfxmeshio.h
    w3d_util.cpp
    w3d_util.h
    w3derr.h
    w3dexclusionlist.cpp
    w3dexclusionlist.h
    ww3d.cpp
    ww3d.h
    ww3dformat.cpp
    ww3dformat.h
    ww3dids.h
)

if(WIN32)
    list(APPEND WW3D2_SRC
        FramGrab.cpp
        framgrab.h
    )
endif()

add_library(corei_ww3d2 INTERFACE)

if(APPLE)
    add_library(core_render_metal STATIC Backend/MetalDevice.mm Backend/MetalShaders.h Backend/MetalShaders.mm)
    target_include_directories(core_render_metal PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    set_target_properties(core_render_metal PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
    target_compile_options(core_render_metal PRIVATE -fobjc-arc -Wall -Wextra)
    target_link_libraries(core_render_metal PUBLIC "-framework Metal" "-framework QuartzCore" "-framework Foundation")
    target_link_libraries(core_render_metal PRIVATE core_retail_shader_cross)
    set_target_properties(core_render_metal PROPERTIES NO_SYSTEM_FROM_IMPORTED ON)
    target_link_libraries(corei_ww3d2 INTERFACE core_render_metal)
    target_compile_definitions(corei_ww3d2 INTERFACE GENERALSX_RENDER_METAL)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Vulkan REQUIRED)
    find_program(GENERALSX_GLSLANG_VALIDATOR glslangValidator REQUIRED)
    set(vulkan_shader_dir "${CMAKE_CURRENT_BINARY_DIR}/vulkan_shaders")
    set(vulkan_shader_headers)
    foreach(stage IN ITEMS Vert Frag)
        string(TOLOWER "${stage}" stage_extension)
        set(shader_name "VulkanPresent${stage}")
        set(shader_source "${CMAKE_CURRENT_SOURCE_DIR}/Backend/Shaders/VulkanPresent.${stage_extension}")
        set(shader_header "${vulkan_shader_dir}/${shader_name}.h")
        add_custom_command(
            OUTPUT "${shader_header}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${vulkan_shader_dir}"
            COMMAND ${GENERALSX_GLSLANG_VALIDATOR} -V --target-env vulkan1.3 --vn ${shader_name} -o "${shader_header}" "${shader_source}"
            DEPENDS "${shader_source}"
            VERBATIM)
        list(APPEND vulkan_shader_headers "${shader_header}")
    endforeach()
    add_library(core_render_vulkan STATIC Backend/VulkanDevice.cpp Backend/VulkanShaders.cpp Backend/RenderMemoryPools.cpp ${vulkan_shader_headers})
    target_include_directories(core_render_vulkan PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${vulkan_shader_dir}")
    set_target_properties(core_render_vulkan PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    target_compile_options(core_render_vulkan PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    target_link_libraries(core_render_vulkan PUBLIC Vulkan::Vulkan SDL3::SDL3)
    target_link_libraries(corei_ww3d2 INTERFACE core_render_vulkan)
    target_compile_definitions(corei_ww3d2 INTERFACE GENERALSX_RENDER_VULKAN)
endif()

target_sources(corei_ww3d2 INTERFACE ${WW3D2_SRC})

# GeneralsX @build fbraz 11/02/2026 BenderAI - Enable FreeType text rendering on Linux/macOS
target_compile_definitions(corei_ww3d2 INTERFACE
    $<$<PLATFORM_ID:Linux,Darwin>:SAGE_USE_FREETYPE>
)

target_include_directories(corei_ww3d2 INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

# GeneralsX @build fbraz 11/02/2026 BenderAI - FreeType2 for Unix text rendering (Linux + macOS Phase 5)
if(UNIX)
    find_package(Freetype REQUIRED)
    # GeneralsX @build felipebraz 20/06/2025 fontconfig needed on macOS too (render2dsentence.cpp uses Locate_Font_FontConfig)
    find_package(Fontconfig REQUIRED)
    # GeneralsX @build felipebraz 24/02/2026 fontconfig static lib (vcpkg) links iconv; must be explicit on macOS
    find_package(Iconv REQUIRED)
endif()

target_link_libraries(corei_ww3d2 INTERFACE
    core_browserengine
    core_retail_shader
    stb
    core_wwlib
    core_wwmath
    corei_platform
    $<$<PLATFORM_ID:Linux>:Freetype::Freetype>
    $<$<PLATFORM_ID:Darwin>:Freetype::Freetype>
    $<$<PLATFORM_ID:Linux>:Fontconfig::Fontconfig>
    $<$<PLATFORM_ID:Darwin>:Fontconfig::Fontconfig>
    $<$<PLATFORM_ID:Darwin>:Iconv::Iconv>
)
