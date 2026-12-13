#pragma once
#include <Arduino.h>
struct File { explicit operator bool() const { return false; } size_t read(uint8_t*, size_t) { return 0; } bool seek(uint32_t) { return false; } void close() {} };
struct LittleFSStub { bool begin(bool) { return false; } File open(const char*, const char*) { return File(); } bool exists(const char*) { return false; } };
static LittleFSStub LittleFS;
