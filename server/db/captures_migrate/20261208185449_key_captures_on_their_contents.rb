class KeyCapturesOnTheirContents < ActiveRecord::Migration[8.1]
  def change
    add_column :captures, :digest, :string
    remove_index :captures, %i[device session browser], unique: true
    add_index :captures, %i[device browser digest], unique: true
  end
end
