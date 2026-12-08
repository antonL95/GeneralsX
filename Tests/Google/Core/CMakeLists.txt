# Core GameEngine code needs a game to compile, so g_googletest and z_googletest compile these sources.
set(COREI_GOOGLETEST_SRC
    GoogleTestMain.cpp
    GameEngine/Common/AsciiStringTest.cpp
    GameEngine/Common/INITest.cpp
    GameEngine/Common/INIAuditTest.cpp
    GameEngine/Common/INIBlockStructureTest.cpp
    GameEngine/Common/INIRetailToleranceTest.cpp
    GameEngine/Common/HeightMapSamplesTest.cpp
    GameEngine/Common/HordeFormationTest.cpp
    GameEngine/Common/RetailPositionalGainTest.cpp
    GameEngine/Common/RetailSuppressionCacheTest.cpp
    GameEngine/Common/RingStealthTimingTest.cpp
    GameEngine/Common/ShroudGeometryTest.cpp
    GameEngine/Common/CastleRulesTest.cpp
    GameEngine/Common/ExperienceLevelRulesTest.cpp
    GameEngine/Common/RotwkLocomotorRulesTest.cpp
    GameEngine/Common/LogicRateTest.cpp
    GameEngine/Common/LogicSnapshotTest.cpp
    GameEngine/Common/RotwkGroupFormationLayoutTest.cpp
    GameEngine/Common/TerrainResourceRulesTest.cpp
    GameEngine/Common/TerrainTrackLimitsTest.cpp
    GameEngine/Common/PathfindCycleGuardTest.cpp
    GameEngine/Common/RetailEconomyRulesTest.cpp
    GameEngine/Common/CommandButtonRulesTest.cpp
    GameEngine/Common/HeroRulesTest.cpp
    GameEngine/Common/AbilityRulesTest.cpp
    GameEngine/Common/AttributeModifierRulesTest.cpp
    GameEngine/Common/CommandPointRulesTest.cpp
    GameEngine/Common/CastleTemplateTest.cpp
    GameEngine/Common/WeaponNuggetRulesTest.cpp
    GameEngine/Common/WeaponSlotSelectionRulesTest.cpp
    GameEngine/Common/RetailFileLayersTest.cpp
    GameEngine/Common/RetailGameTextTest.cpp
    GameEngine/Common/RetailTestCommandRegistryTest.cpp
    GameEngine/Common/INIMathTest.cpp
    GameEngine/Common/RetailStrategicChoiceTest.cpp
    GameEngine/Common/INIPreprocessorTest.cpp
    GameEngine/Common/INILegacyLinesTest.cpp
    GameEngine/Common/BitFlagsCrcTest.cpp
    GameEngine/Common/DeferredListOpsTest.cpp
    GameEngine/Common/RenderHandOverSlotTest.cpp
    GameEngine/Common/RetailConditionMatchTest.cpp
    GameEngine/Common/DrawScriptTest.cpp
    GameEngine/Common/UpgradeMaskTest.cpp
    GameEngine/Common/MapPlayerRosterTest.cpp
    GameEngine/Common/PlayerTemplateRulesTest.cpp
    GameEngine/Common/BfmeAssetPathTest.cpp
    GameEngine/Common/BfmeScriptRulesTest.cpp
    GameEngine/Common/FontSubstitutionTest.cpp
    GameEngine/Common/UiAnchorTest.cpp
    GameEngine/Common/UiHudRulesTest.cpp
    GameEngine/Common/UiLayoutDumpTest.cpp
    GameEngine/Common/UiNineSliceTest.cpp
    GameEngine/Common/UiPixelSpaceTest.cpp
    GameEngine/Common/UiRadialRingTest.cpp
    GameEngine/Common/UiRelayoutTest.cpp
    GameEngine/Common/WeightedAudioRulesTest.cpp
    GameEngine/GameLogic/MoodAttackRandomTest.cpp
    Libraries/Compression/CompressionManagerTest.cpp
    Libraries/WW3D2/W3dBfmeChunksTest.cpp
    Libraries/WW3D2/MeshLoadLimitsTest.cpp
    Libraries/WW3D2/DynamicBufferLimitsTest.cpp
    Libraries/WW3D2/W3dNameCopyTest.cpp
    Libraries/WW3D2/W3dFxMaterialTest.cpp
    Libraries/WW3D2/RetailFxTest.cpp
    Libraries/WW3D2/RenderTextureConvertTest.cpp
    Libraries/WW3D2/RenderTextureDescTest.cpp
    Libraries/WW3D2/RenderTextureDirtyRectTest.cpp
    Libraries/WW3D2/RenderTextureFormatTest.cpp
    Libraries/WW3D2/RenderTextureSamplerTest.cpp
    Libraries/WW3D2/FontNamesTest.cpp
    Libraries/WW3D2/RetailPassTableTest.cpp
    Libraries/WW3D2/RetailPassTest.cpp
    Libraries/RetailShader/RetailShaderTest.cpp
    Libraries/RetailShader/RetailShaderCacheTest.cpp
    Libraries/RetailShader/RetailShaderEffectStateTest.cpp
    Libraries/RetailShader/RetailShaderFixedDrawTest.cpp
    Libraries/RetailShader/RetailShaderFixedFunctionTest.cpp
    Libraries/RetailShader/RetailShaderHandWrittenTest.cpp
    Libraries/RetailShader/RetailShadowLayerSpecTest.cpp
    Libraries/RetailShader/RetailShaderLibraryTest.cpp
    Libraries/RetailShader/RetailShaderSpirvBuilderTest.cpp
    Libraries/RetailShader/RetailShaderSpirvWriterTest.cpp
)

add_library(corei_googletest INTERFACE)

target_sources(corei_googletest INTERFACE ${COREI_GOOGLETEST_SRC})

target_include_directories(corei_googletest INTERFACE
    "${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2")

target_link_libraries(corei_googletest INTERFACE
    core_retail_shader_cross
    depsi_googletest
    GTest::gtest
)
