#pragma once
#include <string>
#include <vector>

// Trim whitespace from both ends of a string
std::string trim(const std::string& s);

// Split a line into tokens by whitespace or commas/tabs
std::vector<std::string> split_tokens(const std::string& line);