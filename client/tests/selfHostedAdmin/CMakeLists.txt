add_executable(test_admin_self_hosted_export
    testAdminSelfHostedExport.cpp
)

target_link_libraries(test_admin_self_hosted_export PRIVATE
    Qt6::Test
    test_common
)

add_executable(test_self_hosted_server_setup
    testSelfHostedServerSetup.cpp
)

target_link_libraries(test_self_hosted_server_setup PRIVATE
    Qt6::Test
    test_common
)

add_executable(test_multiple_exports
    testMultipleExports.cpp
)

target_link_libraries(test_multiple_exports PRIVATE
    Qt6::Test
    test_common
)

add_test(NAME AdminSelfHostedExportTest COMMAND test_admin_self_hosted_export)
add_test(NAME SelfHostedServerSetupTest COMMAND test_self_hosted_server_setup)
add_test(NAME MultipleExportsTest COMMAND test_multiple_exports)

add_executable(test_xray_vps_matrix
    testXrayVpsMatrix.cpp
)

target_link_libraries(test_xray_vps_matrix PRIVATE
    Qt6::Test
    test_common
)

add_test(NAME XrayVpsMatrixTest COMMAND test_xray_vps_matrix)

add_executable(test_ssh_host_key
    testSshHostKey.cpp
)

target_link_libraries(test_ssh_host_key PRIVATE
    Qt6::Test
    test_common
)

add_test(NAME SshHostKeyTest COMMAND test_ssh_host_key)

add_executable(test_sftp_host_key
    testSftpHostKey.cpp
)

target_link_libraries(test_sftp_host_key PRIVATE
    Qt6::Test
    test_common
)

add_test(NAME SftpHostKeyTest COMMAND test_sftp_host_key)

amnezia_copy_runtime_dlls()
