class CreatePresentationTranslations < ActiveRecord::Migration[8.1]
  def up
    create_table :presentation_translations do |t|
      t.references :presentation, null: false, foreign_key: { on_delete: :cascade }
      t.string :locale, null: false
      t.string :title, null: false
      t.text :body, null: false, default: ""

      t.timestamps
    end

    add_index :presentation_translations, %i[presentation_id locale], unique: true

    execute <<~SQL.squish
      INSERT INTO presentation_translations (presentation_id, locale, title, body, created_at, updated_at)
      SELECT id, 'en', title, body, created_at, updated_at FROM presentations
    SQL

    remove_column :presentations, :title, :string
    remove_column :presentations, :body, :text
  end

  def down
    add_column :presentations, :title, :string, null: false, default: ""
    add_column :presentations, :body, :text, null: false, default: ""

    execute <<~SQL.squish
      UPDATE presentations
      SET title = COALESCE((SELECT title FROM presentation_translations WHERE presentation_id = presentations.id ORDER BY CASE locale WHEN 'en' THEN 0 ELSE 1 END, id LIMIT 1), ''),
          body = COALESCE((SELECT body FROM presentation_translations WHERE presentation_id = presentations.id ORDER BY CASE locale WHEN 'en' THEN 0 ELSE 1 END, id LIMIT 1), '')
    SQL

    drop_table :presentation_translations
  end
end
