// Mateo Engineering Studio Pro - stage factory
#pragma once

#include "Stages.h"
#include "EqStages.h"
#include "CompStages.h"
#include "NetlistStage.h"

namespace mateo::engine
{

//==============================================================================
inline std::unique_ptr<Stage> makeStage (StageType t)
{
    switch (t)
    {
        case StageType::InputLine:          return std::make_unique<LineStage> (false);
        case StageType::OutputLine:         return std::make_unique<LineStage> (true);
        case StageType::TransformerNickel:  return std::make_unique<TransformerStage> (models::coreNickel(), 2.0, 150.0);
        case StageType::TransformerSteel:   return std::make_unique<TransformerStage> (models::coreSiliconSteel(), 1.0, 300.0);
        case StageType::TransformerVintage: return std::make_unique<TransformerStage> (models::coreVintageSteel(), 1.0, 450.0);
        case StageType::Tube12AX7:          return std::make_unique<TubeStage> (models::triode12AX7());
        case StageType::Tube12AU7:          return std::make_unique<TubeStage> (models::triode12AU7());
        case StageType::BjtClassA:          return std::make_unique<BjtStage> (models::bjtVintageGermaniumLikeNPN(), true);
        case StageType::BjtModern:          return std::make_unique<BjtStage> (models::bjtSmallSignalNPN(), false);
        case StageType::OpAmpConsole:       return std::make_unique<OpAmpStage> (models::opAmpConsole(), 16.0, 1.0);
        case StageType::OpAmpDiscrete:      return std::make_unique<OpAmpStage> (models::opAmpDiscreteClassA(), 24.0, 0.86);
        case StageType::OpAmpModern:
        {
            auto s = std::make_unique<OpAmpStage> (models::opAmpModernLowNoise(), 17.0, 1.0);
            s->setInputImpedance (1e6);   // FET-input modern op-amp: a true high-impedance buffer
            return s;
        }
        case StageType::OpAmpVintage:       return std::make_unique<OpAmpStage> (models::opAmpVintage741(), 15.0, 0.93);
        case StageType::PentodeEF86:        return std::make_unique<PentodeStage>();
        case StageType::EqPassive:          return std::make_unique<PassiveEqStage>();
        case StageType::EqConsole:          return std::make_unique<ConsoleEqStage>();
        case StageType::CompVca:            return std::make_unique<CompressorStage> (CompressorStage::Kind::Vca);
        case StageType::CompOpto:           return std::make_unique<CompressorStage> (CompressorStage::Kind::Opto);
        case StageType::CompFet:            return std::make_unique<CompressorStage> (CompressorStage::Kind::Fet);
        case StageType::CompVariMu:         return std::make_unique<CompressorStage> (CompressorStage::Kind::VariMu);
        case StageType::CustomNetlist:      return std::make_unique<NetlistProxyStage>();
        case StageType::None:
        case StageType::Count:              break;
    }
    return {};
}

} // namespace mateo::engine
