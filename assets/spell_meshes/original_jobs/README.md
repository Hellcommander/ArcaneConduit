# Arcane Conduit original mesh work

This is an authoring job and reference list, with no finished assets or installable content. Each entry in references.json includes the spell description or header excerpt, the proposed visual interpretation and the source identifier. The five solid subjects are the initial queue. The ten other briefs are pending review. A span is assembled from individual accepted links.

The input descriptions come from ArcaneConduit/spells/catalog.json and SFCoreFixes/plugins/ArcaneConduit/src on the D drive. describe.py refreshes those excerpts. The December 15 audit already accounts for the packed bolt looks. These jobs cover the missing visible effects separately.

queue_studies.py uses the shared AAMT GPU Hub with no queue timeout. Do not run two workers on this folder. The worker uses SD for new reference images, TRELLIS for reconstruction and fit.py for preliminary cleanup, orientation, resizing and shape edits. Output stays in FreshStudies. Review the generated image and four views against the description. A silhouette score is only a filter. Check link openings, attachment axes, surface quality and visible artifacts manually before accepting a model. Do not substitute a test fixture for a generated asset.

shapes.py supplies scale and silhouette targets for alignment. It supplies no production mesh vertices. Sizes are provisional. build.py creates staged game files for fitted candidates from their own geometry and texture. It uses the existing Arcane Conduit NIF container and shader layout for compatibility. verify.py checks the staged files. test_export.py runs in its own ExportTest directory and never contributes to production assets.

These scripts depend on the installed AAMT, SFMAG and Arcane Conduit tools, Python, NumPy, Pillow, trimesh and SciPy on this machine. The scripts do not install or activate any game content.
