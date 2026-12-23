#pragma once

class Account;
class Dashboard;
class History;
class Medications;
class QGuiApplication;
class QQmlApplicationEngine;
class SyncBridge;
class Takes;

// The demo's own settings file, icons and language. Call after the app's names are set and
// before the translation is loaded.
void prepareDemo();

// Wires the demo world into the app and, with SHOT_PLAN/SHOT_DIR, runs the screenshots.
// Call before the engine loads Main.qml. Only in builds with KLADDE_DEMO.
void startDemo(QGuiApplication &app, QQmlApplicationEngine &engine, Account &account, Dashboard &dashboard,
               History &history, Medications &medications, Takes &takes, SyncBridge &sync);
