class InferPairingsOfUnitsWithTheirTags < ActiveRecord::Migration[8.1]
  def up
    Unit::PairingInference.new.record
  end

  def down
  end
end
