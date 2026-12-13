class AddChannelSeenAtToUnits < ActiveRecord::Migration[8.1]
  def change
    add_column :units, :channel_seen_at, :datetime
  end
end
