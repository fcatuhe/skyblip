class AddSessionIndexToCaptures < ActiveRecord::Migration[8.1]
  def change
    add_index :captures, %i[device session browser], unique: true
  end
end
