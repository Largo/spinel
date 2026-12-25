sleep 0.03
$tries = ($tries || 0) + 1
raise "first try" if $tries == 1
class FailsOnce; end
