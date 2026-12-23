.pragma library

// Names of HealthLog's metric kinds and modules. The server sends i18n keys meant for its own
// bundle; the app names the kinds itself, in its own translations.
function title(kind) {
    const titles = {
        steps: qsTr("Steps"),
        sleep: qsTr("Sleep"),
        pulse: qsTr("Pulse"),
        restingHeartRate: qsTr("Resting heart rate"),
        heartRateVariability: qsTr("Heart rate variability"),
        weight: qsTr("Weight"),
        bloodPressure: qsTr("Blood pressure"),
        bodyFat: qsTr("Body fat"),
        glucose: qsTr("Glucose"),
        totalBodyWater: qsTr("Body water"),
        boneMass: qsTr("Bone mass"),
        oxygenSaturation: qsTr("Oxygen saturation"),
        mood: qsTr("Mood"),
        recovery: qsTr("Recovery (HRV, resting heart rate)"),
        bmi: qsTr("BMI")
    }
    return titles[kind] || kind
}

// The Breeze icon of a kind. Android has no icon theme: a new one also goes to app/icons/.
function icon(kind) {
    const icons = {
        steps: "office-chart-bar",
        sleep: "system-suspend",
        pulse: "waveform",
        restingHeartRate: "waveform",
        heartRateVariability: "waveform",
        weight: "speedometer",
        bloodPressure: "love",
        bodyFat: "format-number-percent",
        glucose: "raindrop",
        totalBodyWater: "raindrop",
        oxygenSaturation: "format-number-percent",
        mood: "smiley"
    }
    return icons[kind] || "office-chart-line"
}
