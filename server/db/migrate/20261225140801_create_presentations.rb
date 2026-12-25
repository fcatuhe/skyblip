class CreatePresentations < ActiveRecord::Migration[8.1]
  def change
    create_table :presentations do |t|
      t.string :token, null: false
      t.text :css, null: false, default: ""

      t.timestamps
    end

    add_index :presentations, :token, unique: true

    create_table :presentation_translations do |t|
      t.references :presentation, null: false, foreign_key: { on_delete: :cascade }
      t.string :locale, null: false
      t.string :title, null: false
      t.text :body, null: false, default: ""

      t.timestamps
    end

    add_index :presentation_translations, %i[presentation_id locale], unique: true
  end
end
