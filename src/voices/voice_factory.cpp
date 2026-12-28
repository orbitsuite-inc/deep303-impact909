#include "voices/voice_factory.hpp"

namespace impact::voices {

namespace {

// Indexed by VoiceId value. Order must match voice_ids.hpp.
constexpr std::array<ChokeGroup, kVoiceCount> kChokeGroups{{
    ChokeGroup::None,    // BassDrum
    ChokeGroup::None,    // SnareDrum
    ChokeGroup::None,    // LowTom
    ChokeGroup::None,    // MidTom
    ChokeGroup::None,    // HighTom
    ChokeGroup::None,    // Rimshot
    ChokeGroup::None,    // Handclap
    ChokeGroup::HiHat,   // ClosedHiHat (choker)
    ChokeGroup::HiHat,   // OpenHiHat (chokeable)
    ChokeGroup::None,    // CrashCymbal
    ChokeGroup::None,    // RideCymbal
}};

bool voiceIsValid(VoiceId voice) noexcept {
    return static_cast<std::size_t>(voice) < kVoiceCount;
}

}  // namespace

VoiceFactory::VoiceFactory()
    : registry_(),
      bassDrum_(),
      snareDrum_(),
      lowTom_(TomVariant::Low),
      midTom_(TomVariant::Mid),
      highTom_(TomVariant::High),
      rimshot_(),
      handclap_(),
      closedHiHat_(HiHatKind::Closed),
      openHiHat_(HiHatKind::Open),
      crashCymbal_(),
      rideCymbal_() {}

ChokeGroup VoiceFactory::chokeGroupOf(VoiceId voice) noexcept {
    if (!voiceIsValid(voice)) {
        return ChokeGroup::None;
    }
    return kChokeGroups[static_cast<std::size_t>(voice)];
}

const std::array<ChokeGroup, kVoiceCount>& VoiceFactory::chokeGroupTable() noexcept {
    return kChokeGroups;
}

std::size_t VoiceFactory::parameterCount(VoiceId voice) noexcept {
    return VoiceParamRegistry::parameterCount(voice);
}

const ParamDescriptor* VoiceFactory::descriptor(VoiceId voice, std::size_t index) noexcept {
    return VoiceParamRegistry::descriptor(voice, index);
}

std::optional<VoiceParamId> VoiceFactory::findParamId(VoiceId voice, std::string_view name) noexcept {
    return VoiceParamRegistry::findId(voice, name);
}

bool VoiceFactory::setParam(VoiceParamId id, double value) noexcept {
    return registry_.setValue(id, value);
}

bool VoiceFactory::getParam(VoiceParamId id, double& out) const noexcept {
    return registry_.getValue(id, out);
}

bool VoiceFactory::setParamNormalized(VoiceParamId id, double normalized) noexcept {
    return registry_.setNormalized(id, normalized);
}

bool VoiceFactory::getParamNormalized(VoiceParamId id, double& out) const noexcept {
    return registry_.getNormalized(id, out);
}

void VoiceFactory::resetVoice(VoiceId voice) noexcept {
    registry_.resetVoice(voice);
}

void VoiceFactory::resetAll() noexcept {
    registry_.resetAll();
}

}  // namespace impact::voices
