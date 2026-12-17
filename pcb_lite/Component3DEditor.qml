import QtQuick
import QtQuick3D
import QtQuick.Controls
import pcb_lite 1.0

Item {
    id: root
    anchors.fill: parent
    focus: true

    property int shapeCount: 0
    property Model selectedModel: null
    property vector3d dragOffset: Qt.vector3d(0, 0, 0)
    property real dragStartY: 0
    property real dragStartMouseY: 0

    property real camYaw: 0
    property real camPitch: -30
    property real camDistance: 23.3
    property real lastX: 0
    property real lastY: 0

    // 2D Footprint sahnesi ile 3D zemin arasındaki ölçek çarpanı
    property real footprintScale: 0.015

    function updateCameraPosition() {
        var yawRad = camYaw * Math.PI / 180.0
        var pitchRad = -camPitch * Math.PI / 180.0
        var horizDist = camDistance * Math.cos(pitchRad)

        mainCamera.position = Qt.vector3d(
            horizDist * Math.sin(yawRad),
            camDistance * Math.sin(pitchRad),
            horizDist * Math.cos(yawRad)
        )
        mainCamera.eulerRotation = Qt.vector3d(camPitch, camYaw, 0)
    }

    // C++ tarafından çağrılan dinamik şekil ekleme fonksiyonu
    function addShape(shapeType) {
        var offsetX = (shapeCount % 5) * 3.5 - 7.0
        var offsetZ = Math.floor(shapeCount / 5) * 3.5 - 3.5
        shapeCount++

        var newObj = null
        if (shapeType === "Cylinder") {
            newObj = cylinderComp.createObject(originNode, {
                "position": Qt.vector3d(offsetX, 1.5, offsetZ)
            })
        } else if (shapeType === "Rectangle") {
            newObj = cubeComp.createObject(originNode, {
                "position": Qt.vector3d(offsetX, 1.5, offsetZ)
            })
        } else if (shapeType === "Cone") {
            newObj = coneComp.createObject(originNode, {
                "position": Qt.vector3d(offsetX, 1.5, offsetZ)
            })
        } else if (shapeType === "Sphere") {
            newObj = sphereComp.createObject(originNode, {
                "position": Qt.vector3d(offsetX, 1.5, offsetZ)
            })
        }

        if (newObj) {
            selectedModel = newObj
            root.forceActiveFocus()
        }
    }

    // C++ tarafından çağrılan STEP dosyası yükleme fonksiyonu
    function addStepModel(filePath) {
        var offsetX = (shapeCount % 5) * 3.5 - 7.0
        var offsetZ = Math.floor(shapeCount / 5) * 3.5 - 3.5
        shapeCount++

        var newObj = stepComp.createObject(originNode, {
            "position": Qt.vector3d(offsetX, 1.5, offsetZ),
            "stepPath": filePath
        })

        if (newObj) {
            selectedModel = newObj
            root.forceActiveFocus()
        }
    }

function clearAllModels() {
        selectedModel = null
        shapeCount = 0
        for (var i = originNode.children.length - 1; i >= 0; i--) {
            var child = originNode.children[i]
            if (child.objectName === "draggablePart") {
                child.destroy()
            }
        }
    }

    // Sahnedeki tüm 3D parçaları C++'a kaydetmek üzere dizi olarak döndürür
    function exportModels() {
        var result = []
        for (var i = 0; i < originNode.children.length; i++) {
            var child = originNode.children[i]
            if (child.objectName !== "draggablePart")
                continue

            result.push({
                "type": child.partType || "STEP",
                "stepFilePath": child.stepPath || "",
                "posX": child.position.x,
                "posY": child.position.y,
                "posZ": child.position.z,
                "scaleX": child.scale.x,
                "scaleY": child.scale.y,
                "scaleZ": child.scale.z,
                "rotX": child.eulerRotation.x,
                "rotY": child.eulerRotation.y,
                "rotZ": child.eulerRotation.z,
                "color": child.customColor.toString()
            })
        }
        return result
    }

    // Kayıtlı bir bileşeni açarken 3D modelleri sahneye geri yükler
    function importModels(models) {
        clearAllModels()
        for (var i = 0; i < models.length; i++) {
            var m = models[i]
            var comp = null
            var props = {
                "position": Qt.vector3d(m.posX, m.posY, m.posZ),
                "scale": Qt.vector3d(m.scaleX, m.scaleY, m.scaleZ),
                "eulerRotation": Qt.vector3d(m.rotX, m.rotY, m.rotZ),
                "customColor": m.color
            }

            if (m.type === "STEP") {
                comp = stepComp
                props["stepPath"] = m.stepFilePath
            } else if (m.type === "Cylinder") {
                comp = cylinderComp
            } else if (m.type === "Rectangle") {
                comp = cubeComp
            } else if (m.type === "Cone") {
                comp = coneComp
            } else if (m.type === "Sphere") {
                comp = sphereComp
            }

            if (comp) {
                comp.createObject(originNode, props)
                shapeCount++
            }
        }
    }

    function deleteSelected() {
        if (selectedModel) {
            var target = selectedModel
            selectedModel = null
            target.destroy()
        }
    }

    function snapToGround() {
        if (selectedModel) {
            selectedModel.position.y = 50.0 * selectedModel.scale.y
        }
    }

    function clearFootprintPads() {
        for (var i = footprintOverlayNode.children.length - 1; i >= 0; i--) {
            footprintOverlayNode.children[i].destroy()
        }
    }

    // C++ tarafından gönderilen Footprint pedlerini 3D zemine referans olarak çizer
    function syncFootprintPads(pads) {
        clearFootprintPads()

        for (var i = 0; i < pads.length; i++) {
            var p = pads[i]
            var posX = p.x * footprintScale
            var posZ = p.y * footprintScale
            var sizeX = Math.max(0.08, p.width * footprintScale)
            var sizeZ = Math.max(0.08, p.height * footprintScale)

            if (p.isRound) {
                var diameter = Math.min(sizeX, sizeZ)
                sizeX = diameter
                sizeZ = diameter
            }

            padOverlayComp.createObject(footprintOverlayNode, {
                "position": Qt.vector3d(posX, 0.02, posZ),
                "scale": Qt.vector3d(sizeX / 100.0, 0.0005, sizeZ / 100.0),
                "isRound": p.isRound,
                "eulerRotation": Qt.vector3d(0, -p.rotation, 0)
            })
        }
    }

    function screenToXZPlane(mouseX, mouseY, planeY) {
        var p0 = view3D.mapTo3DScene(Qt.vector3d(mouseX, mouseY, 10))
        var p1 = view3D.mapTo3DScene(Qt.vector3d(mouseX, mouseY, 100))
        var dir = p1.minus(p0)

        if (Math.abs(dir.y) < 0.0001)
            return Qt.vector3d(0, planeY, 0)

        var t = (planeY - p0.y) / dir.y
        return Qt.vector3d(p0.x + dir.x * t, planeY, p0.z + dir.z * t)
    }

    Component.onCompleted: updateCameraPosition()

    // --- KLAVYE KISAYOLLARI ---
    Keys.onPressed: (event) => {
        if (!root.selectedModel) return

        if (event.key === Qt.Key_Delete || event.key === Qt.Key_X) {
            root.deleteSelected()
            event.accepted = true
        } else if (event.key === Qt.Key_R) {
            root.selectedModel.eulerRotation.y = (root.selectedModel.eulerRotation.y + 45) % 360
            event.accepted = true
        } else if (event.key === Qt.Key_G) {
            root.snapToGround()
            event.accepted = true
        } else if (event.key === Qt.Key_Left) {
            root.selectedModel.position.x -= 0.25
        } else if (event.key === Qt.Key_Right) {
            root.selectedModel.position.x += 0.25
        } else if (event.key === Qt.Key_Up) {
            root.selectedModel.position.z -= 0.25
        } else if (event.key === Qt.Key_Down) {
            root.selectedModel.position.z += 0.25
        }
    }

    // --- 3D SAHNE ---
    View3D {
        id: view3D
        anchors.fill: parent
        camera: mainCamera

        environment: SceneEnvironment {
            clearColor: "#1e1e1e"
            backgroundMode: SceneEnvironment.Color
        }

        PerspectiveCamera {
            id: mainCamera
        }

        Node {
            id: originNode

            DirectionalLight {
                eulerRotation.x: -45
                eulerRotation.y: 35
                brightness: 1.2
                castsShadow: true
            }

            // Referans Zemin Düzlemi
            Model {
                source: "#Rectangle"
                scale: Qt.vector3d(0.2, 0.2, 1)
                eulerRotation.x: -90
                materials: PrincipledMaterial {
                    baseColor: "#2c3e50"
                    roughness: 0.8
                }
            }

            // Footprint sekmesinden yansıtılan referans pedlerin kapsayıcısı
            Node {
                id: footprintOverlayNode
            }
        }
    }

    // --- FARE KONTROLLERİ ---
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true

        onPressed: (mouse) => {
            root.forceActiveFocus()
            root.lastX = mouse.x
            root.lastY = mouse.y

            if (mouse.button === Qt.LeftButton) {
                var hit = view3D.pick(mouse.x, mouse.y)
                if (hit.objectHit && hit.objectHit.objectName === "draggablePart") {
                    root.selectedModel = hit.objectHit
                    root.dragStartY = root.selectedModel.position.y
                    root.dragStartMouseY = mouse.y
                    var hitPlanePos = root.screenToXZPlane(mouse.x, mouse.y, root.selectedModel.position.y)
                    root.dragOffset = root.selectedModel.position.minus(hitPlanePos)
                } else {
                    root.selectedModel = null
                }
            }
        }

        onPositionChanged: (mouse) => {
            if ((mouse.buttons & Qt.LeftButton) && root.selectedModel) {
                if (mouse.modifiers & Qt.ShiftModifier) {
                    var dyWorld = (root.dragStartMouseY - mouse.y) * 0.05
                    root.selectedModel.position.y = Math.max(0.0, root.dragStartY + dyWorld)
                } else {
                    var targetPos = root.screenToXZPlane(mouse.x, mouse.y, root.selectedModel.position.y)
                    root.selectedModel.position = targetPos.plus(root.dragOffset)
                }
            } else if (mouse.buttons & Qt.RightButton) {
                var dx = mouse.x - root.lastX
                var dy = mouse.y - root.lastY
                root.camYaw -= dx * 0.4
                root.camPitch = Math.max(-85, Math.min(-5, root.camPitch - dy * 0.4))
                root.updateCameraPosition()
            }

            root.lastX = mouse.x
            root.lastY = mouse.y
        }

        onWheel: (wheel) => {
            var delta = wheel.angleDelta.y > 0 ? -2.0 : 2.0
            root.camDistance = Math.max(5.0, Math.min(80.0, root.camDistance + delta))
            root.updateCameraPosition()
        }
    }

    // --- SAĞ ÖZELLİKLER PANELİ ---
    Rectangle {
        id: inspectorPanel
        visible: root.selectedModel !== null
        width: 245
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 10
        height: panelCol.implicitHeight + 20
        color: "#252526"
        border.color: "#3e3e42"
        border.width: 1
        radius: 6

        MouseArea { anchors.fill: parent }

        Column {
            id: panelCol
            anchors.fill: parent
            anchors.margins: 10
            spacing: 7

            Text {
                text: "Transform & Material"
                color: "#e3f2ff"
                font.bold: true
                font.pixelSize: 12
            }

            // ZEMİNE GÖRE YÜKSEKLİK (ELEVATION)
            Text { text: "Zeminden Yükseklik"; color: "#aaaaaa"; font.pixelSize: 10 }

            Row {
                spacing: 6
                Text { text: "H"; color: "#51cf66"; width: 14; anchors.verticalCenter: parent.verticalCenter; font.bold: true }
                Slider {
                    width: 162; from: 0.0; to: 15.0; stepSize: 0.05
                    value: root.selectedModel ? root.selectedModel.position.y : 1.5
                    onMoved: if (root.selectedModel) root.selectedModel.position.y = value
                }
                Text {
                    text: root.selectedModel ? root.selectedModel.position.y.toFixed(2) : "0.00"
                    color: "#51cf66"
                    width: 34
                    horizontalAlignment: Text.AlignRight
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 10
                    font.bold: true
                }
            }

            Button {
                text: "Zemine Tam Oturt (G)"
                width: parent.width
                height: 26
                onClicked: root.snapToGround()
            }

            // BOYUTLANDIRMA (SCALE X / Y / Z)
            Text { text: "Boyut (En / Yükseklik / Derinlik)"; color: "#aaaaaa"; font.pixelSize: 10 }

            Row {
                spacing: 6
                Text { text: "X"; color: "#ff6b6b"; width: 14; anchors.verticalCenter: parent.verticalCenter; font.bold: true }
                Slider {
                    width: 162; from: 0.005; to: 0.15; stepSize: 0.002
                    value: root.selectedModel ? root.selectedModel.scale.x : 0.03
                    onMoved: if (root.selectedModel) root.selectedModel.scale.x = value
                }
                Text {
                    text: root.selectedModel ? (root.selectedModel.scale.x * 100).toFixed(2) : "0.00"
                    color: "#ff6b6b"
                    width: 34
                    horizontalAlignment: Text.AlignRight
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 10
                    font.bold: true
                }
            }
            Row {
                spacing: 6
                Text { text: "Y"; color: "#51cf66"; width: 14; anchors.verticalCenter: parent.verticalCenter; font.bold: true }
                Slider {
                    width: 162; from: 0.005; to: 0.15; stepSize: 0.002
                    value: root.selectedModel ? root.selectedModel.scale.y : 0.03
                    onMoved: if (root.selectedModel) root.selectedModel.scale.y = value
                }
                Text {
                    text: root.selectedModel ? (root.selectedModel.scale.y * 100).toFixed(2) : "0.00"
                    color: "#51cf66"
                    width: 34
                    horizontalAlignment: Text.AlignRight
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 10
                    font.bold: true
                }
            }
            Row {
                spacing: 6
                Text { text: "Z"; color: "#339af0"; width: 14; anchors.verticalCenter: parent.verticalCenter; font.bold: true }
                Slider {
                    width: 162; from: 0.005; to: 0.15; stepSize: 0.002
                    value: root.selectedModel ? root.selectedModel.scale.z : 0.03
                    onMoved: if (root.selectedModel) root.selectedModel.scale.z = value
                }
                Text {
                    text: root.selectedModel ? (root.selectedModel.scale.z * 100).toFixed(2) : "0.00"
                    color: "#339af0"
                    width: 34
                    horizontalAlignment: Text.AlignRight
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 10
                    font.bold: true
                }
            }

            // DÖNDÜRME (ROTATION X / Y)
            Text { text: "Döndürme (Yatay / Dikey)"; color: "#aaaaaa"; font.pixelSize: 10 }

            Row {
                spacing: 6
                Text { text: "Y°"; color: "#ffd43b"; width: 16; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 10; font.bold: true }
                Slider {
                    width: 160; from: 0; to: 360; stepSize: 15
                    value: root.selectedModel ? root.selectedModel.eulerRotation.y : 0
                    onMoved: if (root.selectedModel) root.selectedModel.eulerRotation.y = value
                }
                Text {
                    text: root.selectedModel ? Math.round(root.selectedModel.eulerRotation.y) + "°" : "0°"
                    color: "#ffd43b"
                    width: 34
                    horizontalAlignment: Text.AlignRight
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 10
                    font.bold: true
                }
            }
            Row {
                spacing: 6
                Text { text: "X°"; color: "#ff922b"; width: 16; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 10; font.bold: true }
                Slider {
                    width: 160; from: 0; to: 360; stepSize: 15
                    value: root.selectedModel ? root.selectedModel.eulerRotation.x : 0
                    onMoved: if (root.selectedModel) root.selectedModel.eulerRotation.x = value
                }
                Text {
                    text: root.selectedModel ? Math.round(root.selectedModel.eulerRotation.x) + "°" : "0°"
                    color: "#ff922b"
                    width: 34
                    horizontalAlignment: Text.AlignRight
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 10
                    font.bold: true
                }
            }

            // RENK SEÇİCİ
            Text { text: "Malzeme Rengi"; color: "#aaaaaa"; font.pixelSize: 10 }
            Row {
                spacing: 8
                Repeater {
                    model: ["#212529", "#ced4da", "#ffbd59", "#d97706", "#4fc3f7", "#81c784"]
                    Rectangle {
                        width: 28; height: 24; radius: 4
                        color: modelData
                        border.color: (root.selectedModel && root.selectedModel.customColor === modelData) ? "#ffffff" : "#555555"
                        border.width: 2
                        MouseArea {
                            anchors.fill: parent
                            onClicked: if (root.selectedModel) root.selectedModel.customColor = modelData
                        }
                    }
                }
            }

            // SİLME BUTONU
            Button {
                text: "Seçili Parçayı Sil (Del)"
                width: parent.width
                height: 26
                onClicked: root.deleteSelected()
            }
        }
    }

    // --- DİNAMİK ŞEKİL ŞABLONLARI ---
    Component {
        id: cylinderComp
        Model {
            id: cylModel
            objectName: "draggablePart"
            pickable: true
            property color customColor: "#4fc3f7"
            source: "#Cylinder"
            scale: Qt.vector3d(0.025, 0.03, 0.025)
            materials: PrincipledMaterial {
                baseColor: cylModel.customColor
                emissiveFactor: root.selectedModel === cylModel ? Qt.vector3d(0.15, 0.15, 0.15) : Qt.vector3d(0, 0, 0)
                metalness: 0.35
                roughness: 0.4
            }
        }
    }

    Component {
        id: cubeComp
        Model {
            id: cubeModel
            objectName: "draggablePart"
            pickable: true
            property color customColor: "#ffbd59"
            source: "#Cube"
            scale: Qt.vector3d(0.03, 0.03, 0.03)
            materials: PrincipledMaterial {
                baseColor: cubeModel.customColor
                emissiveFactor: root.selectedModel === cubeModel ? Qt.vector3d(0.15, 0.15, 0.15) : Qt.vector3d(0, 0, 0)
                metalness: 0.25
                roughness: 0.5
            }
        }
    }

    Component {
        id: coneComp
        Model {
            id: coneModel
            objectName: "draggablePart"
            pickable: true
            property color customColor: "#81c784"
            source: "#Cone"
            scale: Qt.vector3d(0.025, 0.03, 0.025)
            materials: PrincipledMaterial {
                baseColor: coneModel.customColor
                emissiveFactor: root.selectedModel === coneModel ? Qt.vector3d(0.15, 0.15, 0.15) : Qt.vector3d(0, 0, 0)
                metalness: 0.25
                roughness: 0.5
            }
        }
    }

    Component {
        id: sphereComp
        Model {
            id: sphereModel
            objectName: "draggablePart"
            pickable: true
            property color customColor: "#f06595"
            source: "#Sphere"
            scale: Qt.vector3d(0.03, 0.03, 0.03)
            materials: PrincipledMaterial {
                baseColor: sphereModel.customColor
                emissiveFactor: root.selectedModel === sphereModel ? Qt.vector3d(0.15, 0.15, 0.15) : Qt.vector3d(0, 0, 0)
                metalness: 0.3
                roughness: 0.35
            }
        }
    }

    // STEP Model Şablonu
    Component {
        id: stepComp
        Model {
            id: stepModel
            objectName: "draggablePart"
            pickable: true
            property string stepPath: ""
            property color customColor: "#ced4da"
            scale: Qt.vector3d(0.03, 0.03, 0.03)

            geometry: StepMeshGeometry {
                sourceFile: stepModel.stepPath
            }

            materials: PrincipledMaterial {
                baseColor: stepModel.customColor
                emissiveFactor: root.selectedModel === stepModel ? Qt.vector3d(0.15, 0.15, 0.15) : Qt.vector3d(0, 0, 0)
                metalness: 0.35
                roughness: 0.4
            }
        }
    }

    // Referans Ped Şablonu (Seçilemez, bakır renkli ince plaka)
    Component {
        id: padOverlayComp
        Model {
            property bool isRound: false
            pickable: false
            source: isRound ? "#Cylinder" : "#Cube"
            materials: PrincipledMaterial {
                baseColor: "#d97706"
                metalness: 0.85
                roughness: 0.25
            }
        }
    }
}