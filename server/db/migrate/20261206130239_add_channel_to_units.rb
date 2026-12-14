class AddChannelToUnits < ActiveRecord::Migration[8.1]
  def change
    add_column :units, :channel, :string
    add_column :units, :channel_from, :string
  end
end
