# The standalone preview is available through the island-preview build target.
# Its opt-in GPU smoke tests live in tests/rendering/.
add_executable(island-preview
    main.cpp
    DebugOverlay.cpp
    TestScene.cpp
    WorldGenPanel.cpp
    WorldGenPanelUi.cpp
)

target_link_libraries(island-preview PRIVATE engine)

lpe_set_project_warnings(island-preview)
