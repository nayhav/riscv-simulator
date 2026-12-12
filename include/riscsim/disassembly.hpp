#ifndef RISCSIM_DISASSEMBLY_HPP
#define RISCSIM_DISASSEMBLY_HPP

#include "riscsim/machine.hpp"

#include <string>

namespace riscsim {

[[nodiscard]] std::string disassemble(const InstructionView& instruction, std::uint32_t pc);

} // namespace riscsim

#endif
