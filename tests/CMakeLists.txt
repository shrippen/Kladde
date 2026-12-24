find_package(Qt6 REQUIRED COMPONENTS Test Gui)

foreach(name test_mapper test_batch test_client test_api test_units test_medication test_newmedication test_plan test_pack test_sideeffect test_reminder test_workout test_session test_outbox test_takeback test_cache)
    qt_add_executable(${name} ${name}.cpp fakeserver.h)
    target_link_libraries(${name} PRIVATE kladde-core Qt6::Test)
    target_compile_definitions(${name} PRIVATE
        KLADDE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
    add_test(NAME ${name} COMMAND ${name})
endforeach()

# The app's account (sign-in, errors, the sync's token) without QML, with a fake sync.
if(KLADDE_APP)
    set(app ${PROJECT_SOURCE_DIR}/app)
    qt_add_executable(test_account test_account.cpp syncbridge_fake.h syncbridge_fake.cpp
        ${app}/account.cpp ${app}/errors.cpp ${app}/syncbridge.cpp)
    target_include_directories(test_account PRIVATE ${app})
    target_link_libraries(test_account PRIVATE kladde-core Qt6::Gui Qt6::Test)
    add_test(NAME test_account COMMAND test_account)

    qt_add_executable(test_entry test_entry.cpp ${app}/entry.cpp ${app}/symptoms.cpp ${app}/entries.cpp ${app}/pending.cpp ${app}/modules.cpp ${app}/accountunits.cpp ${app}/errors.cpp)
    target_include_directories(test_entry PRIVATE ${app})
    target_link_libraries(test_entry PRIVATE kladde-core Qt6::Test)
    add_test(NAME test_entry COMMAND test_entry)

    # Every model of the app, with a server the test answers for.
    foreach(name test_modules test_pending test_entries test_medications test_takes test_packs test_sideeffects test_reminders test_dosecalendar test_history test_workouts test_workoutcalendar)
        qt_add_executable(${name} ${name}.cpp appfixture.h ${app}/modules.cpp ${app}/accountunits.cpp ${app}/dashboard.cpp ${app}/medications.cpp ${app}/takes.cpp ${app}/packs.cpp ${app}/sideeffects.cpp ${app}/reminders.cpp ${app}/dosecalendar.cpp ${app}/workouts.cpp ${app}/workoutcalendar.cpp ${app}/monthpage.cpp ${app}/symptoms.cpp ${app}/moments.cpp ${app}/arrangement.cpp
            ${app}/history.cpp ${app}/entry.cpp ${app}/entries.cpp ${app}/pending.cpp ${app}/errors.cpp)
        target_include_directories(${name} PRIVATE ${app})
        target_link_libraries(${name} PRIVATE kladde-core Qt6::Test)
        add_test(NAME ${name} COMMAND ${name})
    endforeach()

    qt_add_executable(test_syncbridge test_syncbridge.cpp syncbridge_fake.h syncbridge_fake.cpp ${app}/syncbridge.cpp ${app}/errors.cpp)
    target_include_directories(test_syncbridge PRIVATE ${app})
    target_link_libraries(test_syncbridge PRIVATE kladde-core Qt6::Gui Qt6::Test)
    target_compile_definitions(test_syncbridge PRIVATE
        KLADDE_SYNC_ERRORS="${PROJECT_SOURCE_DIR}/android/sync/src/main/java/de/arianw/kladde/sync/SyncError.kt")
    add_test(NAME test_syncbridge COMMAND test_syncbridge)

    qt_add_executable(test_serialqueue test_serialqueue.cpp ${app}/serialqueue.h ${app}/serialqueue.cpp)
    target_include_directories(test_serialqueue PRIVATE ${app})
    target_link_libraries(test_serialqueue PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME test_serialqueue COMMAND test_serialqueue)

    qt_add_executable(test_demo test_demo.cpp ${app}/demo/demobackend.cpp ${app}/demo/demomedication.cpp)
    target_include_directories(test_demo PRIVATE ${app}/demo)
    target_link_libraries(test_demo PRIVATE kladde-core Qt6::Test)
    add_test(NAME test_demo COMMAND test_demo)

    # Pages with their C++ objects, the QML from the sources.
    find_package(Qt6 REQUIRED COMPONENTS Quick)
    foreach(name test_views test_medicineview test_logview test_workoutsview test_remindersview)
        qt_add_executable(${name} ${name}.cpp viewfixture.h homepage.h ${app}/arrangement.cpp ${app}/modules.cpp ${app}/accountunits.cpp ${app}/entry.cpp ${app}/entries.cpp ${app}/pending.cpp
            ${app}/dashboard.cpp ${app}/medications.cpp ${app}/takes.cpp ${app}/packs.cpp ${app}/sideeffects.cpp ${app}/reminders.cpp ${app}/dosecalendar.cpp ${app}/workouts.cpp ${app}/workoutcalendar.cpp ${app}/monthpage.cpp ${app}/symptoms.cpp ${app}/moments.cpp ${app}/history.cpp ${app}/errors.cpp ${app}/account.cpp ${app}/syncbridge.cpp syncbridge_fake.h syncbridge_fake.cpp)
        target_include_directories(${name} PRIVATE ${app})
        target_link_libraries(${name} PRIVATE kladde-core Qt6::Quick Qt6::Test)
        target_compile_definitions(${name} PRIVATE KLADDE_QML="${app}/qml")
        add_test(NAME ${name} COMMAND ${name})
        # The app's style (main.cpp): its paddings decide what fits.
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Material")
    endforeach()
endif()

if(KLADDE_APP AND NOT KLADDE_DEMO)
    add_test(NAME no_demo_in_app COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:kladde> -P ${CMAKE_CURRENT_SOURCE_DIR}/no_demo.cmake)
endif()

# Resources the app loads at run time: QML files in the qrc, icons bundled for Android.
find_package(Python3 COMPONENTS Interpreter)
if(KLADDE_APP AND Python3_FOUND)
    add_test(NAME app_resources COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_resources.py)
endif()

# Kladde's calls against HealthLog's API description, where HEALTHLOG_OPENAPI names it.
if(Python3_FOUND)
    add_test(NAME healthlog_contract COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_contract.py)
    set_tests_properties(healthlog_contract PROPERTIES SKIP_RETURN_CODE 77)
endif()
