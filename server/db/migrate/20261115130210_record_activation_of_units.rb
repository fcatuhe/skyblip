class RecordActivationOfUnits < ActiveRecord::Migration[8.1]
  class Unit < ActiveRecord::Base; end

  def up
    Unit.update_all(product: "go", activated_at: Unit.arel_table[:created_at])
  end

  def down
  end
end
