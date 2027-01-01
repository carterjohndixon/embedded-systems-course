# Top-level CMake file. Every ESP-IDF project starts with these lines.
# Rename the project on the last line (new_idf_project.sh does it for you).
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(week01b_sensor_watchdog)
