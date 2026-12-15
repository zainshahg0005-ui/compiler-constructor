#ifndef X86_CODEGEN_H
#define X86_CODEGEN_H

#include "cfg_ir.h"
#include <string>

std::string emitX86_64(const CfgProgram& cfgProgram);

#endif // X86_CODEGEN_H
