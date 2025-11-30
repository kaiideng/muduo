add_executable(service_registry main.cc ServiceRegistry.cc AlarmModule.cc)
target_link_libraries(service_registry muduo_net muduo_base pthread)
