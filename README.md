# PCB Lite

PCB Lite is a PCB design tool written in C++ with Qt 6. It combines schematic capture, footprint and board layout, and a 3D preview in one application.

## Features

- **Schematic:** Place components, draw wires, add pins, lines, rectangles, triangles, ellipses and curves, and add text and name/reference labels.
- **Library:** Create your own components with SMD and THT pads, shapes and pin definitions. Edit and delete components.
- **Footprint and board:** Use round, rectangular, octagonal and rounded-rectangle pads. Draw the board outline, route tracks between pads, and see unconnected connections as ratsnest lines.
- **3D view:** Display the board, pads, tracks and STEP-based component models with Qt Quick.
- **Project:** Save and open projects as `.pcblite` files.
- **Printing:** Preview an A3 landscape sheet for Schematic, Footprint & Board and 3D. Enter project information (project name, drawn by, approved by, scale, revision, revision description and date). Print to a printer or save as PDF.

## Requirements

- Windows
- Visual Studio 2022
- Qt 6 (for example 6.12.0, `msvc2022_64`) and the Qt Visual Studio Tools extension
- Qt modules: **Core, Gui, Widgets, Quick, QuickWidgets, PrintSupport** (without PrintSupport, the printing code will not compile)
- [vcpkg](https://github.com/microsoft/vcpkg) with the `opencascade` package (declared in `vcpkg.json`, used to read STEP models)

## Build

1. Clone the repository:
   ```
   git clone https://github.com/alperentuydes/pcb_lite.git
   ```
2. Open `pcb_lite.sln` in Visual Studio.
3. In the project's Qt settings, make sure the Qt modules are enabled, especially PrintSupport.
4. Enable vcpkg integration with `vcpkg integrate install`.
5. Build and run in the **x64 Debug** or **x64 Release** configuration.

## Usage

- **File > New Project:** Create a project by entering a name and choosing a folder.
- **Components > Create Library:** Define a new component. The library is saved to `libraries/components.json` next to the application executable.
- **Schematic:** Place components with "Add Component", then connect their pins with wires. The Footprint tab updates from the schematic automatically.
- **Footprint:** Draw the board outline on the Footprint tab, then use **Route** to draw tracks between pads.
- **File > Save Project:** Saves the project as `<project folder>/<project name>.pcblite`.
- **File > Open Project:** Opens a previously saved `.pcblite` file.
- **File > Print Project:** Opens the preview window. If "PDF Format" is checked, the sheets are saved as a PDF. Otherwise, the printer dialog opens.

## Project structure

| File | Description |
|---|---|
| `pcb_lite/pcb_lite.cpp` | Main window, menus, project save/open and printing |
| `pcb_lite/SchematicScene.*` | Schematic drawing scene |
| `pcb_lite/FootprintScene.*` | Footprint and board scene |
| `pcb_lite/ComponentLibrary.*` | Component library data structures |
| `pcb_lite/Component3DEditor.qml` | 3D view (Qt Quick) |
| `pcb_lite/StepMeshGeometry.*` | STEP model loading |

## Known limitations

- Label positions are not saved to the project file. Only the component's position and rotation are saved.
- The 3D sheet in the print preview is a snapshot of the current 3D view, so open the 3D tab before printing.
- Octagonal and rounded-rectangle pads are approximated in the 3D view.
- The application asks whether to save when closing a project tab, even if nothing has changed, because change tracking is not implemented yet.

## License

No license has been chosen yet. [Add a license here, for example MIT.]
