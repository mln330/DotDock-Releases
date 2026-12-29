# DotDock enclosure: Brassworks / Instrument Edition

**Current matched pair (front v2, December 23 correction)** (millimeters and already placed in print orientation):

- [01-Brassworks-Instrument-Bezel-NO-SUPPORTS.stl](print/01-Brassworks-Instrument-Bezel-NO-SUPPORTS.stl)
- [02-Graphite-Portrait-Stand-CONTINUOUS-POSTS.stl](print/02-Graphite-Portrait-Stand-CONTINUOUS-POSTS.stl)

Front v2 fixes the mirrored outward-facing text and opens all four 3.6 mm screw passages through the original 1.2 mm caps and modeled threaded collars. The bore centers are x = -23.35/+24.55 mm, y = ±47.25 mm. The drawing is face-down in the STL: view the outward underside for the legible lettering. [Actual mesh-rendered outward face](validation/front-v2-outward-face.png). Blender ray checks independently found 4/4 fully clear bores at radius 1.7 mm, no non-manifold edges, and one positive-volume part. The rear STL is unchanged; real assembly and screw length remain unverified.

Do not substitute earlier rear revisions: those had localized unsupported structures near the collar or side rail. The current design extends **all four** mounting posts continuously toward the rear shell. It preserves the original asymmetric hole coordinates (x ≈ -23.35/+24.55 mm; y ≈ ±47.25 mm in assembly space); do not mirror or assume centered horizontal positions. The shell extension stays within its nominal projected mounting footprint. The front relief and USB channel are preserved. Digital cross-section testing found no detached islands at 0.2 mm layer sampling, with one small local unsupported segment (~1.08 mm); this is not a slicer's final extrusion toolpath. The rear is a single closed solid in mesh inspection. Compare all layers in your slicer and dry-fit before final tightening.

The nominal reference speaker pocket was evaluated at 43 × 30 × 11 mm and the port opening at both short ends. An actual speaker, actual plug body and PCB connector positions have not been physically measured. Board suppliers sometimes use the same screen dimensions with different electrical or mechanical boards. Do not buy a board solely because its listing has the same screen size.

## CAD sources

`cad/` preserves OpenSCAD sources, inherited geometric inputs, and the Blender mesh finalization script. The front derives from the original bezel; the rear uses the original collar geometry and a portrait wedge shell. The latest rear CAD source is `cad/rear-pillars-v2.scad`. Its Blender finalization removes two tiny enclosed, reversed CAD sliver volumes; use the exact current STL for printing, not an intermediate export. The historical script records the development working directory; if reproducing it, adapt its input/output directory to your checkout and review the import/export targets first.

## Attribution and license

Original enclosure: **SaltyAce**, *Case for Hosyond ESP32 3.5 Inch Display (CYD)*, [Printables model 1759221](https://www.printables.com/model/1759221-case-for-hosyond-esp32-35-inch-display-cyd). Adaptations: portrait stand, decorative bezel detailing, cable/speaker clearances, and continuous screw posts. Adapted CAD source headers identify the original as **CC BY-NC-SA 4.0**, not the software license. [Creative Commons license](https://creativecommons.org/licenses/by-nc-sa/4.0/).

The original creator page was not retrievable during this documentation pass; the model ID and creator match indexed model metadata. Reconfirm the exact creator page and license/version before public redistribution or commercial use. Until that review, keep these files private and do not sell prints or relicense them under Apache-2.0. Preserve original credit and clearly identify modifications when redistribution is permitted.
