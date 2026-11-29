class AddNetworkAndReportCapsToActivationCaps < ActiveRecord::Migration[8.1]
  def change
    add_column :activation_caps, :new_units_per_network_per_day, :integer, null: false, default: 5
    add_column :activation_caps, :reported_units_per_day, :integer, null: false, default: 100
    add_column :activation_caps, :reported_units_per_network_per_day, :integer, null: false, default: 20
    add_check_constraint :activation_caps, "new_units_per_network_per_day > 0", name: "activation_caps_new_units_per_network_positive"
    add_check_constraint :activation_caps, "reported_units_per_day > 0", name: "activation_caps_reported_units_positive"
    add_check_constraint :activation_caps, "reported_units_per_network_per_day > 0", name: "activation_caps_reported_units_per_network_positive"
  end
end
