class AddExpiresAtToOAuthClients < ActiveRecord::Migration[8.1]
  def change
    add_column :oauth_clients, :expires_at, :datetime
  end
end
