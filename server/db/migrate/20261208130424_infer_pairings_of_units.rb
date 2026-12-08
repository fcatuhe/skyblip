class InferPairingsOfUnits < ActiveRecord::Migration[8.1]
  def up
    Unit.reset_column_information
    Unit::PairingInference.new.record
  end

  def down
    Unit.pairing_inferred.update_all(paired_tag: nil, pairing_source: nil, pairing_seen_at: nil)
  end
end
