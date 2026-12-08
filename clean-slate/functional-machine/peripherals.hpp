#pragma once
#include "cold-machine.hpp"
namespace f03 {
// External keyboard switch state: A8..A15 select half-rows, D0..D4
// active low. Coordinate mapping from archived U13.9 and frozen HMI.
// Source ownership/duplicate host presses belong to the HMI, not the bus.
struct KeyboardMatrix{
 std::array<uint8_t,8> rows{}; // pressed bits, one = closed switch
 void clear(){rows.fill(0);}
 void set(unsigned row,unsigned col,bool down){
  if(row>=8||col>=5)throw std::out_of_range("keyboard cell");
  const auto bit=uint8_t(1u<<col);
  if(down)rows[row]|=bit;
  else rows[row]&=uint8_t(~bit);
 }
 int columns(unsigned high)const{
  unsigned pressed=0;
  for(unsigned row=0;row<8;row++)
   if(!(high&(1u<<row)))pressed|=rows[row];
  return int(0x1f&~pressed);
 }
};
struct Peripherals{
 KeyboardMatrix keyboard;
 bool ear=false; // external digital EAR level, idle low per U13.9
 int input(const Bus& b)const{
  if(b.iorq!=0||b.rd!=0||b.address<0||(b.address&1))return Z;
  return 0x60|(ear?0x80:0)|keyboard.columns(unsigned(b.address)>>8);
 }
};
// The same CPU, ULA and native timebase as the cold BASIC candidate.
// No separate keyboard scheduler, PC hook or direct RAM input.
struct PeripheralMachine:ColdMachine{
 Peripherals ports;
 explicit PeripheralMachine(Rom r):ColdMachine(std::move(r)){}
 const View& step(){return step_port(ports.input(cpu.bus));}
};
}
