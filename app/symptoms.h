#pragma once

#include "api.h"

#include <QString>

// Side effects in words.
namespace Symptoms {

QString word(kladde::Symptom symptom);
// "mild" for 1 to "extreme" for 5.
QString severity(int level);

} // namespace Symptoms
