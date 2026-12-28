require_relative "init_machine"

p InitMachine::LENGTH, InitMachine::PAGE == InitMachine.page, InitMachine::CLOCK, InitMachine.late?
date = InitMachine.fill(0)
p date, date.encoding
p InitMachine.fill(1_700_000_000)
p date.equal?(InitMachine.fill(0))

p InitMachine::Waiter, InitMachine::Waiter.superclass, InitMachine::Waiter.instance_methods(false)
p InitMachine::Waiter < IO, InitMachine::Waiter.respond_to?(:over), $stdout.is_a?(InitMachine::Waiter)
p InitMachine::Raw, InitMachine::Raw.superclass, InitMachine::Raw < BasicSocket
