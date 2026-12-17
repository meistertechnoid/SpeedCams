// Test-only state retained by the PluginApp between tile library loads.
struct RenderTest {
    unsigned *manager, *sceneManager, *factory;
    unsigned controller, baseTable, focus;
    unsigned frames, cells, skippedMenu, skippedPage, resumes, unchanged;
    unsigned loads, releases, closes, error;
};