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
        medications: qsTr("Medication"),
        recovery: qsTr("Recovery (HRV, resting heart rate)"),
        bmi: qsTr("BMI"),
        ketones: qsTr("Ketones"),
        bodyTemperature: qsTr("Body temperature"),
        fatMass: qsTr("Fat mass"),
        fatFreeMass: qsTr("Fat-free mass"),
        leanBodyMass: qsTr("Lean mass"),
        muscleMass: qsTr("Muscle mass"),
        visceralFat: qsTr("Visceral fat"),
        waistCircumference: qsTr("Waist"),
        waistToHeight: qsTr("Waist to height"),
        gripStrength: qsTr("Grip strength"),
        pain: qsTr("Pain"),
        distance: qsTr("Distance"),
        activeEnergy: qsTr("Active energy"),
        flightsClimbed: qsTr("Floors climbed"),
        workouts: qsTr("Trainings"),
        respiratoryRate: qsTr("Breathing rate"),
        vo2Max: qsTr("VO₂max")
    }
    return titles[kind] || kind
}

// The sports HealthLog sorts trainings into; another name stays as it is.
function sport(name) {
    const sports = {
        walking: qsTr("Walking"),
        running: qsTr("Running"),
        cycling: qsTr("Cycling"),
        hiking: qsTr("Hiking"),
        swimming: qsTr("Swimming"),
        rowing: qsTr("Rowing"),
        elliptical: qsTr("Elliptical trainer"),
        stairClimber: qsTr("Stair climber"),
        yoga: qsTr("Yoga"),
        mindAndBody: qsTr("Mind and body"),
        strength: qsTr("Strength"),
        hiit: qsTr("Intervals (HIIT)"),
        dance: qsTr("Dancing"),
        golf: qsTr("Golf"),
        badminton: qsTr("Badminton"),
        tennis: qsTr("Tennis"),
        basketball: qsTr("Basketball"),
        soccer: qsTr("Football"),
        crossTraining: qsTr("Cross training"),
        mixedCardio: qsTr("Mixed cardio"),
        other: qsTr("Training")
    }
    return sports[name] || name || sports.other
}

// A unit in the user's language: the server and core/ write it in English.
// Steps need none, the name says it.
function unit(name) {
    const units = { bpm: qsTr("bpm"), steps: "" }
    return units[name] ?? name
}

// "kg, today 07:30", under the figure of a value.
function under(metric) {
    return [unit(metric.unit), metric.when].filter(part => part.length > 0).join(", ")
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
