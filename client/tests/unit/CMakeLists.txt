function(add_new_test target source)
    add_executable(${target}
        ${source}
        ${ARGN}
    )

    target_link_libraries(${target} PRIVATE
        Qt6::Test
        test_common
    )
endfunction()

add_new_test(test_api_subscription_plans_model testApiSubscriptionPlansModel.cpp)
add_new_test(test_awg_config_model           testAwgConfigModel.cpp)
add_new_test(test_wireguard_config_model     testWireGuardConfigModel.cpp)
add_new_test(test_sftp_config_model          testSftpConfigModel.cpp)
add_new_test(test_tor_config_model           testTorConfigModel.cpp)
add_new_test(test_mt_proxy_config_model      testMtProxyConfigModel.cpp)
add_new_test(test_socks5_proxy_config_model  testSocks5ProxyConfigModel.cpp)
add_new_test(test_tproxy_config_model        testTProxyConfigModel.cpp)
add_new_test(test_telemt_config_model        testTelemtConfigModel.cpp)
add_new_test(test_ui_client_management_model testClientManagementModel.cpp)
add_new_test(test_ui_containers_model        testContainersModel.cpp)
add_new_test(test_ui_language_model          testLanguageModel.cpp)
add_new_test(test_ui_language_controller     testLanguageUiController.cpp)
add_new_test(test_ui_protocols_model         testProtocolsModel.cpp)
add_new_test(test_ui_servers_model           testServersModel.cpp)
add_new_test(test_ui_servers_ui_controller   testServersUiController.cpp)

add_test(NAME ApiSubscriptionPlansModelTest COMMAND test_api_subscription_plans_model)
add_test(NAME AwgConfigModelTest        COMMAND test_awg_config_model)
add_test(NAME WireGuardConfigModelTest  COMMAND test_wireguard_config_model)
add_test(NAME SftpConfigModelTest       COMMAND test_sftp_config_model)
add_test(NAME TorConfigModelTest        COMMAND test_tor_config_model)
add_test(NAME MtProxyConfigModelTest    COMMAND test_mt_proxy_config_model)
add_test(NAME Socks5ProxyConfigModelTest COMMAND test_socks5_proxy_config_model)
add_test(NAME TProxyConfigModelTest     COMMAND test_tproxy_config_model)
add_test(NAME TelemtConfigModelTest     COMMAND test_telemt_config_model)
add_test(NAME ClientManagementModelTest COMMAND test_ui_client_management_model)
add_test(NAME ContainersModelTest       COMMAND test_ui_containers_model)
add_test(NAME LanguageControllerTest    COMMAND test_ui_language_controller)
add_test(NAME LanguageModelTest         COMMAND test_ui_language_model)
add_test(NAME ProtocolsModelTest        COMMAND test_ui_protocols_model)
add_test(NAME ServersModelTest          COMMAND test_ui_servers_model)
add_test(NAME ServersUiControllerTest   COMMAND test_ui_servers_ui_controller)

amnezia_copy_runtime_dlls()
