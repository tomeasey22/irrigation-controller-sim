/**
 * @file site_defaults.h
 * @brief Factory settings, used on first power-up or when stored settings are corrupt.
 */
#pragma once
#include "model.h"

/// Fills s with the factory settings (an example nursery). Does not seal it.
void loadFactoryDefaults(Settings& s);
