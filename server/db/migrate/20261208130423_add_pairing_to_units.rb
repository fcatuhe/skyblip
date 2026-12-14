class AddPairingToUnits < ActiveRecord::Migration[8.1]
  def change
    add_column :units, :paired_tag, :integer
    add_index :units, :paired_tag
    add_check_constraint :units, "paired_tag BETWEEN 0 AND 65535", name: "units_paired_tag_is_a_tag"
    add_column :units, :pairing_source, :string
    add_column :units, :pairing_seen_at, :datetime
  end
end
